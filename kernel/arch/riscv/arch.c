/*
 *                               POK header
 *
 * The following file is a part of the POK project. Any modification should
 * be made according to the POK licence. You CANNOT use this file or a part
 * of a file for your own project.
 *
 * For more information on the POK licence, please see our LICENCE FILE
 *
 * Please follow the coding guidelines described in doc/CODING_GUIDELINES
 *
 *                                      Copyright (c) 2026 POK team
 */

#include <arch.h>
#include <bsp.h>
#include <core/partition-status-syscall.h>
#include <core/partition.h>
#include <core/sched.h>
#include <core/small-partition-event.h>
#include <core/small-partition-handler.h>
#include <core/small-partition-semaphore.h>
#include <core/small-partition-stack.h>
#include <core/small-partition-worker.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <core/time.h>
#include <libc.h>

#include "../rp2350/rp2350.h"

#define REGION_SIZE (16u * 1024u)
#define SLOT_SIZE (2 * REGION_SIZE)
#define MSTATUS_MPP (3u << 11)
#define MSTATUS_MPIE (1u << 7)
#define PMP_NAPOT 0x18u
#define PMP_RX 0x05u
#ifdef POK_RP2350_RISCV_QEMU
#define PMP_RW 0x03u
#else
/* RP2350-E6: Hazard3 swaps the standard R and X bits. */
#define PMP_RW 0x06u
#endif
#define REG32(addr) (*(volatile uint32_t *)(addr))
#ifdef POK_RP2350_RISCV_QEMU
#define MTIME_LOW REG32(0x0200bff8)
#define MTIME_HIGH REG32(0x0200bffc)
#define MTIMECMP_LOW REG32(0x02004000)
#define MTIMECMP_HIGH REG32(0x02004004)
#define TICK_CYCLES 10000u /* QEMU virt timebase is 10 MHz. */
#else
#define MTIME_CTRL REG32(0xd00001a4)
#define MTIME_LOW REG32(0xd00001b0)
#define MTIME_HIGH REG32(0xd00001b4)
#define MTIMECMP_LOW REG32(0xd00001b8)
#define MTIMECMP_HIGH REG32(0xd00001bc)
#define TICK_CYCLES (RP2350_XOSC_HZ / 1000u)
#endif

extern char _idlestack[], _partition_ram[];

struct context {
  uint32_t x[32];
  uint32_t pc;
  uint32_t status;
};

_Static_assert(__builtin_offsetof(struct context, pc) == 128 &&
                   __builtin_offsetof(struct context, status) == 132,
               "RISC-V trap frame layout");
_Static_assert(POK_CONFIG_NB_PROCESSORS == 1, "Only hart 0 is supported");
_Static_assert(POK_CONFIG_NB_PARTITIONS <= 3, "Only three partition slots");

static struct context contexts[POK_CONFIG_NB_THREADS], idle_context;
static uint32_t current_context;
static uint64_t restart_after[POK_CONFIG_NB_PARTITIONS], next_tick;
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
static bool_t restart_warm[POK_CONFIG_NB_PARTITIONS];
#endif

static __attribute__((noreturn)) void fatal(void) {
  static const char message[] = "POK Hazard3 kernel fault\n";
  pok_cons_write(message, sizeof(message) - 1);
  for (;;)
    asm volatile("wfi");
}

static void compare(uint64_t deadline) {
  MTIMECMP_LOW = -1u;
  MTIMECMP_HIGH = (uint32_t)(deadline >> 32);
  MTIMECMP_LOW = (uint32_t)deadline;
}

pok_ret_t pok_bsp_time_init(void) {
#ifndef POK_RP2350_RISCV_QEMU
  MTIME_CTRL = 0;
  MTIME_LOW = 0;
  MTIME_HIGH = 0;
#endif
  compare(~(uint64_t)0);
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_init(void) {
#ifndef POK_RP2350_RISCV_QEMU
  /* Unlocked PMP entries must not restrict the M-mode kernel. */
  asm volatile("csrw 0xbd0, zero" ::: "memory"); /* PMPCFGM0 */
#endif
  /* No unlocked entries may survive the Boot ROM's handoff. */
  asm volatile("csrw pmpcfg0, zero; csrw pmpcfg1, zero" ::: "memory");
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_preempt_disable(void) {
  asm volatile("csrci mstatus, 8" ::: "memory");
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_preempt_enable(void) {
  asm volatile("csrsi mstatus, 8" ::: "memory");
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_idle(void) {
  for (;;)
    asm volatile("wfi");
}

void pok_shutdown(void) {
  pok_arch_preempt_disable();
  pok_rp2350_bootsel();
  pok_arch_idle();
}

static bool_t contains(uint32_t base, uint32_t size, uint32_t addr,
                       uint32_t length) {
  return addr >= base && length <= size && addr - base <= size - length;
}

#include <core/small-partition-fifo.h>
#include <core/small-partition-sampling.h>

static void syscall(struct context *ctx, uint32_t pid) {
  const uint32_t base = pok_partitions[pid].base_addr;
  const uint32_t addr = ctx->x[11], length = ctx->x[12], arity = ctx->x[17];
  pok_ret_t result = POK_ERRNO_EPERM;
  ctx->pc += 4; /* ECALL is always a 32-bit instruction. */
  switch (ctx->x[10]) {
#ifdef POK_CONFIG_ARM_FIFO_DEPTH
  case ARM_FIFO_SVC:
    ctx->x[10] =
        arity == 2 ? fifo_call(base, pid, addr, length) : FIFO_INVALID_PARAM;
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    if (fifo_wait[POK_SCHED_CURRENT_THREAD].pending)
      pok_sched_thread(TRUE);
#endif
    return;
#endif
#ifdef POK_CONFIG_ARM_SAMPLING_CHANNELS
  case ARM_SAMPLING_SVC:
    ctx->x[10] = arity == 2 ? sampling_call(base, pid, addr, length) : 3;
    return;
#endif
  case POK_SYSCALL_CONSWRITE:
    if (arity != 2 || length > 128 || !contains(base, SLOT_SIZE, addr, length))
      result = POK_ERRNO_EINVAL;
    else
      result = pok_cons_write((const char *)addr, length) ? POK_ERRNO_OK
                                                          : POK_ERRNO_EINVAL;
    break;
#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK) ||                                \
    defined(POK_CONFIG_ARM_FIFO_BLOCKING) ||                                   \
    defined(POK_NEEDS_SMALL_APEX_WORKER)
  case POK_SYSCALL_THREAD_STOP:
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    if (fifo_pending_peer(pid, arity, addr, length)) {
      fifo_cancel(addr);
      pok_sched_stop_thread(addr);
      result = POK_ERRNO_OK;
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(pid, arity, addr, length)) {
      result = pok_thread_stop_apex(addr);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_stop_peer(pid, arity, addr, length);
#endif
#ifdef POK_NEEDS_SMALL_APEX_WORKER
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    if ((result == POK_ERRNO_MODE || result == POK_ERRNO_EPERM) &&
        !(addr < POK_CONFIG_NB_THREADS && small_event_waiting[addr]))
#endif
      result = pok_small_worker_ready_peer(pid, POK_SYSCALL_THREAD_STOP, arity,
                                           addr, length);
#endif
    break;
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  case POK_SMALL_EVENT_WAIT_SVC:
    result = pok_small_event_wait(pid, arity, addr, length);
    break;
  case POK_SMALL_EVENT_STATE_SVC:
    result = pok_small_event_state(pid, arity, addr, length);
    if (result == POK_ERRNO_OK && length == POK_SMALL_EVENT_SET) {
      ctx->x[10] = result;
      pok_sched_thread(TRUE);
      return;
    }
    break;
#endif
#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  case POK_SYSCALL_LOCKOBJ_OPERATION:
    result =
        pok_small_semaphore_operation(pid, arity, addr, length, REGION_SIZE);
    break;
#endif
  case POK_SYSCALL_LOCKOBJ_CREATE:
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_create(pid, arity, addr, length, REGION_SIZE);
    if (result != POK_ERRNO_EINVAL && result != POK_ERRNO_EPERM)
      break;
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    result = pok_small_semaphore_create(pid, arity, addr, length, REGION_SIZE);
#endif
    break;
#endif
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
#ifdef POK_CONFIG_RISCV_NUMERIC_FAULT_MASK
  case POK_SYSCALL_ERROR_SOFTWARE_DIVIDE:
    if (arity != 2 || addr != 0 || length != 0) {
      result = POK_ERRNO_EINVAL;
      break;
    }
    if ((POK_CONFIG_RISCV_NUMERIC_FAULT_MASK & (1u << pid)) &&
        POK_CURRENT_PARTITION.mode == POK_PARTITION_MODE_NORMAL &&
        POK_CURRENT_PARTITION.thread_error &&
        POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_main &&
        POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error) {
      pok_error_declare(POK_ERROR_KIND_NUMERIC_ERROR);
      POK_CURRENT_PARTITION.error_status.failed_addr = 0;
      pok_sched_stop_thread(POK_SCHED_CURRENT_THREAD);
      pok_sched_activate_error_thread();
      return;
    }
    break;
#endif
  case POK_SYSCALL_ERROR_RAISE_APPLICATION_ERROR:
    result = pok_small_handler_raise(pid, arity, addr, length, REGION_SIZE);
    break;
  case POK_SYSCALL_ERROR_GET:
    result = pok_small_handler_get(pid, arity, addr, length, REGION_SIZE);
    break;
  case POK_SYSCALL_ERROR_HANDLER_CREATE:
    result = pok_small_handler_create(pid, arity, addr, length, REGION_SIZE);
    break;
#endif
  case POK_SYSCALL_PARTITION_GET_ID:
  case POK_SYSCALL_PARTITION_GET_PERIOD:
  case POK_SYSCALL_PARTITION_GET_DURATION:
  case POK_SYSCALL_PARTITION_GET_LOCK_LEVEL:
  case POK_SYSCALL_PARTITION_GET_OPERATING_MODE:
  case POK_SYSCALL_PARTITION_GET_START_CONDITION:
    result = pok_partition_status_syscall(ctx->x[10], arity, addr,
                                          base + REGION_SIZE, REGION_SIZE);
    break;
#ifdef POK_NEEDS_SMALL_APEX_WORKER
  case POK_SYSCALL_THREAD_ID:
    if (POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid))
      result = pok_small_worker_id(pid, arity, addr, length, REGION_SIZE);
    break;
  case POK_SYSCALL_THREAD_STOPSELF:
    if (arity != 2 || addr != 0 || length != 0) {
      result = POK_ERRNO_EINVAL;
      break;
    }
    if (!(POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)) ||
        !pok_small_worker_can_stop_self(pid))
      break;
    pok_sched_stop_self();
    return;
  case POK_SYSCALL_THREAD_SET_PRIORITY:
    if (arity != 2 || !(POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)))
      break;
    result = pok_small_worker_set_priority(pid, addr, length);
    break;
  case POK_SYSCALL_THREAD_CREATE:
    if (arity == 2 && (POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)))
      result = pok_small_worker_create(pid, addr, length, REGION_SIZE);
    break;
  case POK_SYSCALL_THREAD_RESUME:
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    if (fifo_pending_peer(pid, arity, addr, length)) {
      result = fifo_suspend_resume(addr, TRUE);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(pid, arity, addr, length)) {
      result = pok_thread_resume_apex(addr);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_suspend_resume(pid, arity, addr, length, TRUE);
    if (result == POK_ERRNO_OK) {
      ctx->x[10] = result;
      pok_sched_thread(TRUE);
      return;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    if ((result == POK_ERRNO_MODE || result == POK_ERRNO_EPERM) &&
        !(addr < POK_CONFIG_NB_THREADS && small_event_waiting[addr]))
#endif
      result = pok_small_worker_ready_peer(pid, POK_SYSCALL_THREAD_RESUME,
                                           arity, addr, length);
    break;
  case POK_SYSCALL_THREAD_SUSPEND_TARGET:
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    if (fifo_pending_peer(pid, arity, addr, length)) {
      result = fifo_suspend_resume(addr, FALSE);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(pid, arity, addr, length)) {
      result = pok_thread_suspend_apex(addr);
      break;
    }
#endif
    if (length == 1) {
#ifdef POK_CONFIG_SMALL_EVENT_MASK
      result = pok_small_event_suspend_resume(pid, arity, addr, length, FALSE);
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
      if ((result == POK_ERRNO_MODE || result == POK_ERRNO_EPERM) &&
          !(addr < POK_CONFIG_NB_THREADS && small_event_waiting[addr]))
#endif
        result = pok_small_worker_ready_peer(
            pid, POK_SYSCALL_THREAD_SUSPEND_TARGET, arity, addr, length);
      break;
    }
    __attribute__((fallthrough)); /* Keep the startup dormant check. */
  case POK_SYSCALL_THREAD_STATUS:
  case POK_SYSCALL_THREAD_DELAYED_START:
    if (arity == 2 && (POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)))
      result =
          pok_small_worker_control(pid, ctx->x[10], addr, length, REGION_SIZE);
    break;
  case POK_SYSCALL_PARTITION_SET_MODE:
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
    if (arity == 2 && length == 0 && addr == POK_PARTITION_MODE_INIT_WARM) {
      if (!(POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)) ||
          pid != POK_SCHED_CURRENT_PARTITION || restart_after[pid] ||
          POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_NORMAL ||
          POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error)
        break;
      restart_warm[pid] = TRUE;
      restart_after[pid] = pok_sched_next_deadline;
      POK_CURRENT_PARTITION.mode = POK_PARTITION_MODE_RESTART;
      POK_CURRENT_THREAD.state = POK_STATE_STOPPED;
      POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
      current_context = pok_threads[IDLE_THREAD].sp;
      return;
    }
#endif
    if (arity == 2 && length == 0 && addr == POK_PARTITION_MODE_NORMAL &&
        (POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)))
      result = pok_partition_set_mode_current(POK_PARTITION_MODE_NORMAL);
    break;
#endif
#if defined(POK_NEEDS_THREAD_SLEEP) && defined(POK_NEEDS_SMALL_APEX_WORKER)
  case POK_SYSCALL_THREAD_PERIOD:
    if (arity != 2 || addr != 1 || length != 0 ||
        !(POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)))
      break;
    if (POK_CURRENT_THREAD.period == 0 ||
        POK_CURRENT_THREAD.period == INFINITE_TIME_VALUE)
      result = POK_ERRNO_MODE;
    else
      result = pok_sched_end_period();
    break;
#endif
#ifdef POK_CONFIG_SMALL_THREAD_SLEEP_MASK
  case POK_SYSCALL_THREAD_SLEEP:
    if (arity != 2 || length != 0 ||
        !(POK_CONFIG_SMALL_THREAD_SLEEP_MASK & (1u << pid)))
      break;
    result = POK_ERRNO_OK;
    POK_CURRENT_THREAD.timer_sleep = TRUE;
    pok_sched_lock_current_thread_timed(POK_GETTICK() + (uint64_t)addr * 1000);
    pok_sched_thread(TRUE);
    break;
#endif
  case POK_SYSCALL_GETTICK:
    if (arity != 2 || (addr & 7u) ||
        !contains(base + REGION_SIZE, REGION_SIZE, addr, sizeof(uint64_t)))
      result = POK_ERRNO_EINVAL;
    else {
      *(uint64_t *)addr = POK_GETTICK();
      result = POK_ERRNO_OK;
    }
    break;
#ifdef POK_NEEDS_SHUTDOWN
  case POK_SYSCALL_SHUTDOWN:
    if (arity != 0)
      result = POK_ERRNO_EINVAL;
    else if (POK_CONFIG_RISCV_SHUTDOWN_MASK & (1u << pid))
      pok_shutdown();
    break;
#endif
  default:
    break;
  }
  ctx->x[10] = result;
}

static void tick(void) {
  next_tick += TICK_CYCLES;
  compare(next_tick);
  pok_tick_counter += 1000000u;
  pok_global_sched();
  const uint8_t pid = POK_SCHED_CURRENT_PARTITION;
  if (restart_after[pid] && pok_tick_counter >= restart_after[pid]) {
    pok_partition_t *part = &pok_partitions[pid];
    if (POK_SCHED_CURRENT_THREAD != IDLE_THREAD)
      fatal();
    memset((void *)(part->base_addr + REGION_SIZE), 0, REGION_SIZE);
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
    part->mode = restart_warm[pid] ? POK_PARTITION_MODE_INIT_WARM
                                   : POK_PARTITION_MODE_INIT_COLD;
    restart_warm[pid] = FALSE;
#else
    part->mode = POK_PARTITION_MODE_INIT_COLD;
#endif
    part->start_condition = HM_PARTITION_RESTART;
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    pok_small_event_restart(pid);
#endif
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    fifo_restart(pid);
#endif
    pok_partition_reinit(pid);
    asm volatile("fence.i" ::: "memory");
    restart_after[pid] = 0;
    pok_global_sched_thread(TRUE);
  }
}

static void map_partition(uint32_t base) {
  if (base) {
    /* Two 16 KiB regions take precedence over a deny-all NAPOT region,
     * which in turn overrides RP2350's hardwired U-mode ROM/MMIO grants.
     * Unlocked entries do not constrain the M-mode kernel. */
    const uint32_t mask = REGION_SIZE / 8 - 1;
    const uint32_t code = (base >> 2) | mask;
    const uint32_t data = ((base + REGION_SIZE) >> 2) | mask;
    const uint32_t deny_all = 0x3fffffffu;
    const uint32_t cfg =
        PMP_NAPOT | PMP_RX | ((PMP_NAPOT | PMP_RW) << 8) | (PMP_NAPOT << 16);
    asm volatile("csrw pmpaddr0, %0; csrw pmpaddr1, %1; csrw pmpaddr2, %2; "
                 "csrw pmpcfg0, %3"
                 :
                 : "r"(code), "r"(data), "r"(deny_all), "r"(cfg)
                 : "memory");
    uint32_t actual;
    asm volatile("csrr %0, pmpcfg0" : "=r"(actual));
    if (actual != cfg)
      fatal();
  } else
    asm volatile("csrw pmpcfg0, zero" ::: "memory");
}

uint32_t pok_riscv_start(void) {
  asm volatile("fence.i" ::: "memory");
  POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
  current_context = pok_threads[IDLE_THREAD].sp;
  uint32_t high, low;
  do {
    high = MTIME_HIGH;
    low = MTIME_LOW;
  } while (high != MTIME_HIGH);
  next_tick = (((uint64_t)high << 32) | low) + TICK_CYCLES;
  compare(next_tick);
#ifndef POK_RP2350_RISCV_QEMU
  MTIME_CTRL = 3; /* Enable and count every clk_sys cycle. */
#endif
  asm volatile("csrs mie, %0" : : "r"(1u << 7) : "memory");
  return current_context;
}

uint32_t pok_riscv_trap(const struct context *saved, uint32_t cause) {
  const uint32_t tid = POK_SCHED_CURRENT_THREAD;
  const bool_t idle = tid == IDLE_THREAD;
  if (tid > IDLE_THREAD ||
      (saved->status & MSTATUS_MPP) != (idle ? MSTATUS_MPP : 0))
    fatal();
  struct context *ctx = (struct context *)current_context;
  memcpy(ctx, saved, sizeof(*ctx));
  if (cause == 0x80000007u)
    tick();
  else if (!idle) {
    const uint8_t pid = pok_threads[tid].partition;
    if (cause == 8)
      syscall(ctx, pid);
    else {
      /* Only synchronous faults attributable to the scheduled U-mode
       * partition are restartable. Kernel faults never enter this path. */
      const char *message;
      switch (cause) {
      case 1:
        message = "POK fault: partition PMP instruction\n";
        break;
      case 5:
      case 7:
        message = "POK fault: partition PMP data\n";
        break;
      case 2:
      case 3:
      case 4:
      case 6:
        message = "POK fault: partition RISC-V exception\n";
        break;
      default:
        fatal();
      }
      if (pid != POK_SCHED_CURRENT_PARTITION || restart_after[pid])
        fatal();
      pok_partitions[pid].mode = POK_PARTITION_MODE_RESTART;
      pok_threads[tid].state = POK_STATE_STOPPED;
      restart_after[pid] = pok_sched_next_deadline;
      POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
      current_context = pok_threads[IDLE_THREAD].sp;
      size_t length = 0;
      while (message[length])
        ++length;
      pok_cons_write(message, length);
    }
  } else
    fatal();

  const uint32_t next = POK_SCHED_CURRENT_THREAD;
  map_partition(next == IDLE_THREAD
                    ? 0
                    : pok_partitions[pok_threads[next].partition].base_addr);
  return current_context;
}

static uint32_t make_context(struct context *ctx, uint32_t top, uint32_t entry,
                             uint32_t arg1, uint32_t arg2, bool_t idle) {
  memset(ctx, 0, sizeof(*ctx));
  ctx->x[2] = top & ~15u;
  ctx->x[10] = arg1;
  ctx->x[11] = arg2;
  ctx->pc = entry;
  /* RP2350-E7: MIE must be enabled even in U-mode. mret copies MPIE. */
  ctx->status = MSTATUS_MPIE | (idle ? MSTATUS_MPP : 0);
  return (uint32_t)ctx;
}

uint32_t pok_context_create(uint32_t id, uint32_t size, uint32_t entry) {
  (void)size;
  return make_context(&idle_context, (uint32_t)_idlestack, entry, id, 0, TRUE);
}

void pok_context_switch(uint32_t *old_sp, uint32_t new_sp) {
  *old_sp = current_context;
  current_context = new_sp;
#ifdef POK_CONFIG_SMALL_THREAD_SLEEP_MASK
  if (POK_SCHED_CURRENT_THREAD < POK_CONFIG_NB_THREADS)
    POK_CURRENT_THREAD.timer_sleep = FALSE;
#endif
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
  const uint32_t tid = POK_SCHED_CURRENT_THREAD;
  if (tid < POK_CONFIG_NB_THREADS && fifo_wait[tid].pending)
    ((struct context *)new_sp)->x[10] = fifo_complete(tid);
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  if (POK_CURRENT_THREAD.apex_sem_pending)
    ((struct context *)new_sp)->x[10] =
        pok_lockobj_complete_apex_sem_wait(POK_SCHED_CURRENT_THREAD);
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  if (pok_small_event_take_grant(POK_SCHED_CURRENT_THREAD))
    ((struct context *)new_sp)->x[10] = POK_ERRNO_OK;
#endif
}

void pok_context_reset(uint32_t size, uint32_t addr) {
  (void)size;
  (void)addr;
}

#ifdef POK_NEEDS_SMALL_APEX_WORKER
void pok_space_context_init(uint32_t frame, uint8_t pid, uint32_t entry,
                            uint8_t affinity, uint32_t stack, uint32_t arg1,
                            uint32_t arg2) {
  (void)pid;
  (void)affinity;
  make_context((struct context *)frame, stack, entry, arg1, arg2, FALSE);
}
#endif

uint32_t pok_space_context_create(uint8_t id, uint32_t entry, uint8_t affinity,
                                  uint32_t stack, uint32_t arg1,
                                  uint32_t arg2) {
  (void)affinity;
  /* The core advances thread_index before allocating the saved context. */
  const uint32_t tid =
      pok_partitions[id].thread_index_low + pok_partitions[id].thread_index - 1;
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  pok_small_event_clear_wait(tid);
#endif
  return make_context(&contexts[tid], stack, entry, arg1, arg2, FALSE);
}

void *pok_bsp_mem_alloc(size_t size) {
  static unsigned int slot;
  if (size != SLOT_SIZE || slot >= POK_CONFIG_NB_PARTITIONS)
    fatal();
  return _partition_ram + SLOT_SIZE * slot++;
}

uint32_t pok_space_base_vaddr(uint32_t addr) { return addr; }

pok_ret_t pok_create_space(uint8_t id, uint32_t addr, uint32_t size) {
  (void)id;
  if ((addr & (REGION_SIZE - 1)) || size != SLOT_SIZE)
    fatal();
  return POK_ERRNO_OK;
}

pok_ret_t pok_space_switch(uint8_t old, uint8_t next) {
  (void)old;
  (void)next;
  return POK_ERRNO_OK;
}

uint32_t pok_thread_stack_addr(uint8_t id, uint32_t local) {
  return pok_partitions[id].base_addr + pok_partitions[id].size -
         (local - 1) * pok_small_partition_stack_size(&pok_partitions[id]);
}

uint8_t multiprocessing_system;
uint8_t pok_get_proc_id(void) { return 0; }
void pok_end_ipi(void) {}
void pok_send_schedule_thread(uint8_t dest) { (void)dest; }
void pok_send_schedule_thread_other_processors(void) {}

void pok_division_by_zero_error(void) { __builtin_trap(); }
