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

#ifdef POK_ARM_LAB
#include "protocol.h"
#ifdef POK_CONFIG_ARM_LAB_UART_OWNER
void pok_lab_init(uint32_t period_ns);
#else
void pok_lab_init(void);
#endif
void pok_lab_receive(uint16_t events[LAB_BATCH_UPDATES]);
unsigned pok_lab_frame_pending(void);
void pok_lab_display(uint32_t update);
void pok_lab_link(unsigned active, unsigned phase);
#endif

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define SYST_CSR REG32(0xe000e010)
#define SYST_RVR REG32(0xe000e014)
#define SYST_CVR REG32(0xe000e018)
#if defined(POK_RP2350_QEMU)
#define CORE_HZ 20000000u /* MPS2 AN521 system clock. */
#elif defined(POK_ARM_RP2350)
#include "../rp2350/rp2350.h"
#define CORE_HZ RP2350_XOSC_HZ
#else
#define CORE_HZ 4000000u
#endif
#define TICK_HZ 1000u
#define REGION_SIZE (16u * 1024u)
#define SLOT_SIZE (2 * REGION_SIZE)
#define MPU_TYPE REG32(0xe000ed90)
#define MPU_CTRL REG32(0xe000ed94)
#define MPU_RNR REG32(0xe000ed98)
#define MPU_RBAR REG32(0xe000ed9c)
#define MPU_RLAR REG32(0xe000eda0)
#define MPU_MAIR0 REG32(0xe000edc0)
#define MPU_RASR REG32(0xe000eda0)
#define MPU_ENABLE (1u << 0)
#define MPU_PRIVDEFENA (1u << 2)
#define MPU_XN (1u << 28)
#define MPU_AP_RW (3u << 24)
#define MPU_AP_RO (6u << 24)
#define MPU_NORMAL_SRAM (7u << 16) /* Shareable, cacheable, bufferable. */
#define MPU_SIZE_16K ((13u << 1) | 1u)
#define SCB_SHCSR REG32(0xe000ed24)
#define SCB_CFSR REG32(0xe000ed28)
#define CFSR_IACCVIOL (1u << 0)
#define CFSR_DACCVIOL (1u << 1)

extern char _idlestack[], _partition_ram[];
static uint32_t current_sp;
static uint64_t restart_after[POK_CONFIG_NB_PARTITIONS];
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
static bool_t restart_warm[POK_CONFIG_NB_PARTITIONS];
#endif

struct exception_frame {
  uint32_t saved[8]; /* r4-r11 */
  uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr;
};

_Static_assert(sizeof(struct exception_frame) == 64, "ARM context layout");
_Static_assert(POK_USER_STACK_SIZE <= REGION_SIZE,
               "Partition stack fits MPU RAM");
_Static_assert(POK_CONFIG_NB_PROCESSORS == 1,
               "POK uses only one Cortex-M core");
_Static_assert(POK_CONFIG_NB_PARTITIONS <= 3, "Only three partition RAM slots");

#if !defined(POK_ARM_RP2350) || defined(POK_RP2350_QEMU)
static void exit_qemu(uint32_t status) {
  /* ARM semihosting SYS_EXIT_EXTENDED. */
  uint32_t block[] = {0x20026, status};
  register uint32_t r0 asm("r0") = 0x20;
  register uint32_t *r1 asm("r1") = block;
  asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
}

#endif

void pok_shutdown(void) {
  pok_arch_preempt_disable();
#if defined(POK_ARM_RP2350) && !defined(POK_RP2350_QEMU)
  pok_rp2350_bootsel();
#else
  exit_qemu(0);
#endif
  pok_arch_idle();
}

__attribute__((noreturn)) void pok_arm_fault(void) {
#ifdef POK_ARM_RP2350
  static const char message[] = "POK Cortex-M33 fault\n";
#else
  static const char message[] = "POK Cortex-M4 fault\n";
#endif
  pok_cons_write(message, sizeof(message) - 1);
#if !defined(POK_ARM_RP2350) || defined(POK_RP2350_QEMU)
  exit_qemu(1);
#endif
  for (;;)
    asm volatile("wfi");
}

#ifdef POK_ARM_LAB
static volatile uint32_t lab_faults[POK_CONFIG_NB_PARTITIONS][8];
void pok_arm_check_psp(uint32_t psp, uint32_t exc_return);
#endif

/* Recover only synchronous faults attributable to the running partition.
 * Stacking faults, imprecise bus faults and faults in handlers stay fatal.
 * In particular, do not inspect or restore the faulting PSP frame. */
uint32_t pok_arm_partition_fault(uint32_t exc_return, uint32_t exception) {
  const uint32_t status = SCB_CFSR;
  const uint32_t tid = POK_SCHED_CURRENT_THREAD;
  if (exc_return != 0xfffffffdu || tid >= IDLE_THREAD)
    pok_arm_fault();

  const uint8_t pid = pok_threads[tid].partition;
  if (pid >= POK_CONFIG_NB_PARTITIONS || pid != POK_SCHED_CURRENT_PARTITION ||
      restart_after[pid])
    pok_arm_fault();

  const char *message;
  if (exception == 4 && status == CFSR_IACCVIOL)
    message = "POK fault: partition MPU instruction\n";
  else if (exception == 4 && status == (CFSR_DACCVIOL | (1u << 7)))
    message = "POK fault: partition MPU data\n";
  else if (exception == 5 &&
           (status == (1u << 8) || (status & ~(1u << 15)) == (1u << 9)))
    message = "POK fault: partition bus\n";
  else if (exception == 6 && status && !(status & ~0x030b0000u))
    /* UNDEFINSTR, INVSTATE, NOCP, UNALIGNED and DIVBYZERO; not INVPC. */
    message = "POK fault: partition usage\n";
  else
    pok_arm_fault();

#ifdef POK_ARM_LAB
  uint32_t psp;
  asm volatile("mrs %0, psp" : "=r"(psp));
  pok_arm_check_psp(psp, exc_return);
  const uint32_t *frame = (const uint32_t *)psp;
  if (!lab_faults[pid][0]) {
    lab_faults[pid][1] = status;
    lab_faults[pid][2] = frame[6];
    lab_faults[pid][3] = frame[5];
    lab_faults[pid][4] = frame[7];
    lab_faults[pid][5] = psp;
    lab_faults[pid][6] = frame[4];
    lab_faults[pid][7] = frame[0];
  }
  ++lab_faults[pid][0];
#endif
  SCB_CFSR = status; /* Write one to clear. */
  pok_partitions[pid].mode = POK_PARTITION_MODE_RESTART;
  pok_threads[tid].state = POK_STATE_STOPPED;
  restart_after[pid] = pok_sched_next_deadline;
  POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
  size_t length = 0;
  while (message[length])
    ++length;
  pok_cons_write(message, length);
  return pok_threads[IDLE_THREAD].sp;
}

static void barrier(void) { asm volatile("dsb; isb" ::: "memory"); }

#ifdef POK_ARM_RP2350
/* Armv8-M PMSAv8: inclusive limit in 32-byte granules. AttrIndx 0
 * selects normal non-cacheable memory. AP 3 is RO, AP 1 is RW;
 * RAM containing data and stacks is execute-never. */
static void mpu_region(uint32_t region, uint32_t base, uint32_t attrs) {
  MPU_RNR = region;
  MPU_RLAR = 0;
  if (attrs) {
    MPU_RBAR = base | attrs;
    MPU_RLAR = ((base + REGION_SIZE - 1) & ~31u) | 1u;
  }
}
#define MPU_CODE_ATTRS (3u << 1)
#define MPU_DATA_ATTRS ((1u << 1) | 1u)
#else
#define MPU_CODE_ATTRS (MPU_AP_RO | MPU_NORMAL_SRAM | MPU_SIZE_16K)
#define MPU_DATA_ATTRS (MPU_XN | MPU_AP_RW | MPU_NORMAL_SRAM | MPU_SIZE_16K)
static void mpu_region(uint32_t region, uint32_t base, uint32_t attrs) {
  MPU_RNR = region;
  MPU_RASR = 0;
  MPU_RBAR = base;
  MPU_RASR = attrs;
}

#endif

pok_ret_t pok_arch_init(void) {
  const uint32_t region_count = (MPU_TYPE >> 8) & 0xffu;
  if (region_count < 2)
    pok_arm_fault();
  MPU_CTRL = 0;
#ifdef POK_ARM_RP2350
  MPU_MAIR0 = 0x44; /* Normal, inner and outer non-cacheable. */
#endif
  for (uint32_t region = 0; region < region_count; ++region)
    mpu_region(region, 0, 0);
  SCB_SHCSR |= 7u << 16; /* MemManage, BusFault and UsageFault. */
  MPU_CTRL = MPU_PRIVDEFENA | MPU_ENABLE;
  barrier();
  REG32(0xe000ed14) |= 1u << 9; /* CCR.STKALIGN */
  /* Equal priority: SysTick must not preempt the SVC scheduler. */
  REG32(0xe000ed1c) = 0; /* SHPR2 (SVC) */
  REG32(0xe000ed20) = 0; /* SHPR3 (SysTick) */
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_preempt_disable(void) {
  asm volatile("cpsid i" ::: "memory");
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_preempt_enable(void) {
  asm volatile("cpsie i" ::: "memory");
  return POK_ERRNO_OK;
}

pok_ret_t pok_arch_idle(void) {
  for (;;)
    asm volatile("wfi");
}

void pok_arm_start_tick(void) {
  POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
#ifdef POK_ARM_LAB
#ifdef POK_CONFIG_ARM_LAB_UART_OWNER
  pok_lab_init(POK_CONFIG_STM32_TIM2_PERIOD_NS);
#else
  pok_lab_init();
#endif
  SYST_RVR = LAB_CORE_HZ / TICK_HZ - 1;
  SYST_CVR = 0;
#endif
  SYST_CSR = 7; /* core clock, IRQ, enable */
}

pok_ret_t pok_bsp_time_init(void) {
  SYST_CSR = 0;
  SYST_RVR = CORE_HZ / TICK_HZ - 1;
  SYST_CVR = 0;
  return POK_ERRNO_OK;
}

uint32_t pok_arm_tick(uint32_t sp) {
  current_sp = sp;
  pok_tick_counter += 1000000000u / TICK_HZ;
  pok_global_sched();

  const uint8_t pid = POK_SCHED_CURRENT_PARTITION;
  if (restart_after[pid] && pok_tick_counter >= restart_after[pid]) {
    pok_partition_t *part = &pok_partitions[pid];
    /* The scheduler selected idle for the restarting slot. No software
     * save of the discarded PSP, and no active RX mapping for this slot. */
    if (POK_SCHED_CURRENT_THREAD != IDLE_THREAD)
      pok_arm_fault();

    /* Only the mutable half needs scrubbing: code was read-only.
     * Reinit then reloads the ELF and constructs a fresh thread frame. */
    volatile uint32_t *ram =
        (volatile uint32_t *)(part->base_addr + REGION_SIZE);
    for (size_t i = 0; i < REGION_SIZE / sizeof(*ram); ++i)
      ram[i] = 0;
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
    pok_partition_reinit(pid);
    restart_after[pid] = 0;
    pok_global_sched_thread(TRUE);
  }
  return current_sp;
}

/* Use actual thread ownership, not the scheduler's slot (which may change
 * during the exception). The idle context has no partition. */
static const pok_partition_t *running_partition(void) {
  uint32_t tid = POK_SCHED_CURRENT_THREAD;
  if (tid == IDLE_THREAD)
    return NULL;
  if (tid >= IDLE_THREAD ||
      pok_threads[tid].partition >= POK_CONFIG_NB_PARTITIONS)
    pok_arm_fault();
  return &pok_partitions[pok_threads[tid].partition];
}

static bool_t contains(uint32_t base, uint32_t size, uint32_t addr,
                       uint32_t length) {
  return addr >= base && length <= size && addr - base <= size - length;
}

/* PSP is controlled by thread mode. Check before the first privileged store
 * through it, and leave room for both parts of the saved context. */
void pok_arm_check_psp(uint32_t psp, uint32_t exc_return) {
  const pok_partition_t *part = running_partition();
  const uint32_t top =
      part ? POK_CURRENT_THREAD.init_stack_addr : (uint32_t)_idlestack;
  const uint32_t size =
      part ? pok_small_partition_stack_size(part) : IDLE_STACK_SIZE;
  const uint32_t software_size = sizeof(((struct exception_frame *)0)->saved);
  if (exc_return != 0xfffffffdu || (psp & 7u) ||
      psp < top - size + software_size ||
      !contains(top - size, size, psp - software_size,
                sizeof(struct exception_frame)))
    pok_arm_fault();
}

/* Install the elected thread's MPU regions before exception return, even
 * across switches to and from the idle thread. Handler mode stays privileged.
 */
uint32_t pok_arm_prepare_return(uint32_t sp) {
  const pok_partition_t *part = running_partition();
  pok_arm_check_psp(sp + sizeof(((struct exception_frame *)0)->saved),
                    0xfffffffdu);
  asm volatile("dsb" ::: "memory");
  if (part) {
    const uint32_t base = part->base_addr;
    mpu_region(0, base, MPU_CODE_ATTRS);
    mpu_region(1, base + REGION_SIZE, MPU_DATA_ATTRS);
  } else {
    mpu_region(0, 0, 0);
    mpu_region(1, 0, 0);
  }
  barrier();
  const uint32_t npriv = part != NULL;
  asm volatile("msr control, %0; isb" : : "r"(npriv) : "memory");
  return sp;
}

#ifdef POK_CONFIG_ARM_FIFO_DEPTH
#include "../../../libpok/include/arinc653/arm-fifo.h"

static struct {
  uint8_t bytes[POK_CONFIG_ARM_FIFO_SIZE];
  uint16_t length;
} fifo[POK_CONFIG_ARM_FIFO_DEPTH];
static unsigned fifo_head, fifo_count;
static bool_t fifo_open[2];

static bool_t fifo_writable(uint32_t base, uint32_t addr, uint32_t size) {
  return contains(base + REGION_SIZE, REGION_SIZE, addr, size);
}

#if defined(POK_ARM_LAB) && defined(POK_CONFIG_ARM_LAB_UART_OWNER)
/* These endpoints use the UART ring and the bounded framebuffer sink,
 * rather than allocating another queue between the APEX call and the driver. */
static bool_t lab_port_name(uint32_t base, uint32_t address, const char *name) {
  for (unsigned i = 0;; ++i) {
    if (!contains(base, SLOT_SIZE, address, i + 1) ||
        ((const char *)address)[i] != name[i])
      return FALSE;
    if (!name[i])
      return TRUE;
  }
}

static uint32_t lab_fifo(uint32_t base, uint32_t owner, uint32_t op,
                         const struct arm_fifo_request *req) {
  static bool_t open[2];
  const bool_t lookup = op == FIFO_CREATE || op == FIFO_ID;
  unsigned index;
  if (owner == POK_CONFIG_ARM_LAB_UART_OWNER &&
      (lookup ? lab_port_name(base, req->address, POK_CONFIG_ARM_LAB_UART_NAME)
              : req->id == 3))
    index = 0;
  else if (owner == POK_CONFIG_ARM_LAB_PIXELS_OWNER &&
           (lookup ? lab_port_name(base, req->address,
                                   POK_CONFIG_ARM_LAB_PIXELS_NAME)
                   : req->id == 4))
    index = 1;
  else
    return (~0u);
  const unsigned length = LAB_BATCH_UPDATES * (index ? 4 : 2);
  if (lookup) {
    if ((req->id & 3) || !fifo_writable(base, req->id, 4))
      return FIFO_INVALID_PARAM;
    if (op == FIFO_CREATE && (req->length != length || req->depth != 1 ||
                              req->direction != !index || req->discipline))
      return FIFO_INVALID_CONFIG;
    if (op == FIFO_ID && !open[index])
      return FIFO_INVALID_MODE;
    *(uint32_t *)req->id = index + 3;
    if (open[index] && op == FIFO_CREATE)
      return FIFO_NO_ACTION;
    open[index] = TRUE;
    return FIFO_OK;
  }
  if (!open[index])
    return FIFO_INVALID_MODE;
  if (op == FIFO_RECV && !index) {
    if ((req->length & 3) || !fifo_writable(base, req->length, 4) ||
        !fifo_writable(base, req->address, length) ||
        (req->length < req->address + length && req->address < req->length + 4))
      return FIFO_INVALID_PARAM;
    uint16_t events[LAB_BATCH_UPDATES];
    pok_lab_receive(events);
    unsigned count = 0;
    while (count < LAB_BATCH_UPDATES && events[count] != LAB_RX_EMPTY)
      ++count;
    if (!count)
      return FIFO_NOT_AVAILABLE;
    memcpy((void *)req->address, events, count * sizeof(*events));
    *(uint32_t *)req->length = count * sizeof(*events);
    return FIFO_OK;
  }
  if (op == FIFO_SEND && index) {
    if ((req->address & 3) || (req->length & 3) || !req->length ||
        req->length > length ||
        !contains(base, SLOT_SIZE, req->address, req->length))
      return FIFO_INVALID_PARAM;
    const uint32_t *updates = (const uint32_t *)req->address;
    const unsigned count = req->length / sizeof(*updates);
    for (unsigned i = 0; i < count; ++i) {
      const uint32_t update = updates[i];
      if (update && (!(update >> 8) || (update >> 8) > LAB_IMAGE_BYTES ||
                     (update & 0xffu) == 0xffu ||
                     ((update >> 8) == LAB_IMAGE_BYTES && i + 1 != count)))
        return FIFO_INVALID_PARAM;
    }
    if (pok_lab_frame_pending())
      return FIFO_NOT_AVAILABLE;
    for (unsigned i = 0; i < count; ++i)
      pok_lab_display(updates[i]);
    return FIFO_OK;
  }
  return FIFO_INVALID_MODE;
}
#endif

static uint32_t fifo_call(uint32_t base, uint32_t owner, uint32_t op,
                          uint32_t addr) {
  struct arm_fifo_request req;
  const bool_t source = owner == POK_CONFIG_ARM_FIFO_SOURCE;
  const unsigned end = source ? 0 : 1;
  const char *name = source ? POK_CONFIG_ARM_FIFO_SOURCE_NAME
                            : POK_CONFIG_ARM_FIFO_DESTINATION_NAME;
  if (!contains(base, SLOT_SIZE, addr, sizeof(req)))
    return FIFO_INVALID_PARAM;
  memcpy(&req, (void *)addr, sizeof(req));
#if defined(POK_ARM_LAB) && defined(POK_CONFIG_ARM_LAB_UART_OWNER)
  const uint32_t device = lab_fifo(base, owner, op, &req);
  if (device != (~0u))
    return device;
#endif
  if (owner != POK_CONFIG_ARM_FIFO_SOURCE &&
      owner != POK_CONFIG_ARM_FIFO_DESTINATION)
    return FIFO_INVALID_CONFIG;
  if (op == FIFO_CREATE || op == FIFO_ID) {
    for (unsigned i = 0;; ++i) {
      if (!contains(base, SLOT_SIZE, req.address, i + 1))
        return FIFO_INVALID_PARAM;
      if (((const char *)req.address)[i] != name[i])
        return FIFO_INVALID_CONFIG;
      if (!name[i])
        break;
    }
    if ((req.id & 3) || !fifo_writable(base, req.id, 4))
      return FIFO_INVALID_PARAM;
    if (op == FIFO_CREATE && (req.length != POK_CONFIG_ARM_FIFO_SIZE ||
                              req.depth != POK_CONFIG_ARM_FIFO_DEPTH ||
                              req.direction != end || req.discipline != 0))
      return FIFO_INVALID_CONFIG;
    if (op == FIFO_ID && !fifo_open[end])
      return FIFO_INVALID_MODE;
    *(uint32_t *)req.id = end + 1;
    if (op == FIFO_CREATE && fifo_open[end])
      return FIFO_NO_ACTION;
    fifo_open[end] = TRUE;
    return FIFO_OK;
  }
  if (req.id != end + 1)
    return FIFO_INVALID_PARAM;
  if (!fifo_open[end])
    return FIFO_INVALID_MODE;
  switch (op) {
  case FIFO_SEND: {
    if (!source)
      return FIFO_INVALID_MODE;
    if (!req.length || req.length > POK_CONFIG_ARM_FIFO_SIZE ||
        !contains(base, SLOT_SIZE, req.address, req.length))
      return FIFO_INVALID_PARAM;
    if (fifo_count == POK_CONFIG_ARM_FIFO_DEPTH)
      return FIFO_NOT_AVAILABLE;
    unsigned tail = (fifo_head + fifo_count) % POK_CONFIG_ARM_FIFO_DEPTH;
    memcpy(fifo[tail].bytes, (void *)req.address, req.length);
    fifo[tail].length = req.length;
    ++fifo_count;
    return FIFO_OK;
  }
  case FIFO_RECV:
    if (source)
      return FIFO_INVALID_MODE;
    if ((req.length & 3) || !fifo_writable(base, req.length, 4) ||
        !fifo_writable(base, req.address, POK_CONFIG_ARM_FIFO_SIZE))
      return FIFO_INVALID_PARAM;
    if (!fifo_count)
      return FIFO_NOT_AVAILABLE;
    if (req.length >= req.address &&
        req.length - req.address < POK_CONFIG_ARM_FIFO_SIZE)
      return FIFO_INVALID_PARAM;
    memcpy((void *)req.address, fifo[fifo_head].bytes, fifo[fifo_head].length);
    *(uint32_t *)req.length = fifo[fifo_head].length;
    fifo_head = (fifo_head + 1) % POK_CONFIG_ARM_FIFO_DEPTH;
    --fifo_count;
    return FIFO_OK;
  case FIFO_STATUS: {
    struct arm_fifo_status status = {fifo_count, POK_CONFIG_ARM_FIFO_DEPTH,
                                     POK_CONFIG_ARM_FIFO_SIZE, end, 0};
    if (!fifo_writable(base, req.address, sizeof(status)))
      return FIFO_INVALID_PARAM;
    memcpy((void *)req.address, &status, sizeof(status));
    return FIFO_OK;
  }
  case FIFO_CLEAR:
    if (source)
      return FIFO_INVALID_MODE;
    fifo_head = fifo_count = 0;
    return FIFO_OK;
  default:
    return FIFO_INVALID_PARAM;
  }
}
#endif

#include <core/small-partition-sampling.h>

uint32_t pok_arm_syscall(uint32_t sp) {
  struct exception_frame *frame = (struct exception_frame *)sp;
  const pok_partition_t *part = running_partition();
  if (!part)
    pok_arm_fault();
  const uint32_t base = part->base_addr;
  const uint32_t addr = frame->r1;
  pok_ret_t result = POK_ERRNO_EPERM;
  /* Do not expose the generic syscall dispatcher to unprivileged ARM
   * callers. Every service here enforces the active partition's permissions,
   * MPU read/write bounds and the ABI before touching partition memory. */
  switch (frame->r0) {
#ifdef POK_CONFIG_ARM_FIFO_DEPTH
  case ARM_FIFO_SVC:
    frame->r0 = frame->r12 == 2 ? fifo_call(base, POK_CURRENT_THREAD.partition,
                                            addr, frame->r2)
                                : FIFO_INVALID_PARAM;
    return sp;
#endif
#ifdef POK_CONFIG_ARM_SAMPLING_CHANNELS
  case ARM_SAMPLING_SVC:
    frame->r0 =
        frame->r12 == 2
            ? sampling_call(base, POK_CURRENT_THREAD.partition, addr, frame->r2)
            : 3;
    return sp;
#endif
  case POK_SYSCALL_CONSWRITE:
    if (frame->r12 != 2 || frame->r2 > 128 ||
        !contains(base, SLOT_SIZE, addr, frame->r2))
      result = POK_ERRNO_EINVAL;
    else
      result = pok_cons_write((const char *)addr, frame->r2) ? POK_ERRNO_OK
                                                             : POK_ERRNO_EINVAL;
    break;
#if defined(POK_ARM_LAB) && !defined(POK_CONFIG_ARM_LAB_UART_OWNER)
  case LAB_RECEIVE:
    if (POK_CURRENT_THREAD.partition != POK_CONFIG_ARM_FIFO_SOURCE)
      break;
    if (frame->r12 != 1 || (addr & 1u) ||
        !contains(base + REGION_SIZE, REGION_SIZE, addr,
                  LAB_BATCH_UPDATES * sizeof(uint16_t)))
      result = POK_ERRNO_EINVAL;
    else {
      pok_lab_receive((uint16_t *)addr);
      result = POK_ERRNO_OK;
    }
    break;
  case LAB_LINK:
    if (POK_CURRENT_THREAD.partition != POK_CONFIG_ARM_FIFO_DESTINATION)
      break;
    if (frame->r12 != 2 || addr > 1 || frame->r2 > LAB_WAVE_PHASE_MASK)
      result = POK_ERRNO_EINVAL;
    else {
      pok_lab_link(addr, frame->r2);
      result = POK_ERRNO_OK;
    }
    break;
  case LAB_DISPLAY:
    if (POK_CURRENT_THREAD.partition != POK_CONFIG_ARM_FIFO_DESTINATION)
      break;
    result = POK_ERRNO_EINVAL;
    if (frame->r12 == 2 && !(addr & 3u) && frame->r2 &&
        frame->r2 <= LAB_BATCH_UPDATES &&
        contains(base + REGION_SIZE, REGION_SIZE, addr,
                 frame->r2 * sizeof(uint32_t))) {
      const uint32_t *updates = (const uint32_t *)addr;
      unsigned i;
      for (i = 0; i < frame->r2; ++i) {
        uint32_t update = updates[i];
        if (update &&
            (!(update >> 8) || (update >> 8) > LAB_IMAGE_BYTES ||
             (update & 0xffu) == 0xffu ||
             ((update >> 8) == LAB_IMAGE_BYTES && i + 1 != frame->r2)))
          break;
      }
      if (i == frame->r2 && pok_lab_frame_pending()) {
        result = POK_ERRNO_UNAVAILABLE;
      } else if (i == frame->r2) {
        for (i = 0; i < frame->r2; ++i)
          pok_lab_display(updates[i]);
        result = POK_ERRNO_OK;
      }
    }
    break;
#endif
#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
  case POK_SYSCALL_THREAD_STOP:
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(POK_CURRENT_THREAD.partition,
                                         frame->r12, addr, frame->r2)) {
      result = pok_thread_stop_apex(addr);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_stop_peer(POK_CURRENT_THREAD.partition, frame->r12,
                                       addr, frame->r2);
#endif
    break;
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  case POK_SMALL_EVENT_WAIT_SVC:
    current_sp = sp;
    frame->r0 = pok_small_event_wait(POK_CURRENT_THREAD.partition, frame->r12,
                                     addr, frame->r2);
    return current_sp;
  case POK_SMALL_EVENT_STATE_SVC:
    result = pok_small_event_state(POK_CURRENT_THREAD.partition, frame->r12,
                                   addr, frame->r2);
    break;
#endif
#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  case POK_SYSCALL_LOCKOBJ_OPERATION:
    current_sp = sp;
    frame->r0 = pok_small_semaphore_operation(
        POK_CURRENT_THREAD.partition, frame->r12, addr, frame->r2, REGION_SIZE);
    return current_sp;
#endif
  case POK_SYSCALL_LOCKOBJ_CREATE:
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_create(POK_CURRENT_THREAD.partition, frame->r12,
                                    addr, frame->r2, REGION_SIZE);
    if (result != POK_ERRNO_EINVAL && result != POK_ERRNO_EPERM)
      break;
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    result = pok_small_semaphore_create(
        POK_CURRENT_THREAD.partition, frame->r12, addr, frame->r2, REGION_SIZE);
#endif
    break;
#endif
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
  case POK_SYSCALL_ERROR_RAISE_APPLICATION_ERROR:
    current_sp = sp;
    frame->r0 = pok_small_handler_raise(
        POK_CURRENT_THREAD.partition, frame->r12, addr, frame->r2, REGION_SIZE);
    return current_sp;
  case POK_SYSCALL_ERROR_GET:
    result = pok_small_handler_get(POK_CURRENT_THREAD.partition, frame->r12,
                                   addr, frame->r2, REGION_SIZE);
    break;
  case POK_SYSCALL_ERROR_HANDLER_CREATE:
    result = pok_small_handler_create(POK_CURRENT_THREAD.partition, frame->r12,
                                      addr, frame->r2, REGION_SIZE);
    break;
#endif
  case POK_SYSCALL_PARTITION_GET_ID:
  case POK_SYSCALL_PARTITION_GET_PERIOD:
  case POK_SYSCALL_PARTITION_GET_DURATION:
  case POK_SYSCALL_PARTITION_GET_LOCK_LEVEL:
  case POK_SYSCALL_PARTITION_GET_OPERATING_MODE:
  case POK_SYSCALL_PARTITION_GET_START_CONDITION:
    result = pok_partition_status_syscall(frame->r0, frame->r12, addr,
                                          base + REGION_SIZE, REGION_SIZE);
    break;
#ifdef POK_NEEDS_SMALL_APEX_WORKER
  case POK_SYSCALL_THREAD_ID:
    if (POK_CONFIG_SMALL_APEX_WORKER_MASK &
        (1u << POK_CURRENT_THREAD.partition))
      result = pok_small_worker_id(POK_CURRENT_THREAD.partition, frame->r12,
                                   addr, frame->r2, REGION_SIZE);
    break;
  case POK_SYSCALL_THREAD_CREATE:
    if (frame->r12 == 2 && (POK_CONFIG_SMALL_APEX_WORKER_MASK &
                            (1u << POK_CURRENT_THREAD.partition)))
      result = pok_small_worker_create(POK_CURRENT_THREAD.partition, addr,
                                       frame->r2, REGION_SIZE);
    break;
  case POK_SYSCALL_THREAD_RESUME:
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(POK_CURRENT_THREAD.partition,
                                         frame->r12, addr, frame->r2)) {
      current_sp = sp;
      frame->r0 = pok_thread_resume_apex(addr);
      return current_sp;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    result = pok_small_event_suspend_resume(POK_CURRENT_THREAD.partition,
                                            frame->r12, addr, frame->r2, TRUE);
#endif
    break;
  case POK_SYSCALL_THREAD_SUSPEND_TARGET:
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
    if (pok_small_semaphore_pending_peer(POK_CURRENT_THREAD.partition,
                                         frame->r12, addr, frame->r2)) {
      result = pok_thread_suspend_apex(addr);
      break;
    }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
    if (frame->r2 == 1) {
      result = pok_small_event_suspend_resume(
          POK_CURRENT_THREAD.partition, frame->r12, addr, frame->r2, FALSE);
      break;
    }
#endif
    __attribute__((fallthrough)); /* Keep the startup dormant check. */
  case POK_SYSCALL_THREAD_STATUS:
  case POK_SYSCALL_THREAD_DELAYED_START:
    if (frame->r12 == 2 && (POK_CONFIG_SMALL_APEX_WORKER_MASK &
                            (1u << POK_CURRENT_THREAD.partition)))
      result = pok_small_worker_control(POK_CURRENT_THREAD.partition, frame->r0,
                                        addr, frame->r2, REGION_SIZE);
    break;
  case POK_SYSCALL_PARTITION_SET_MODE:
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
    if (frame->r12 == 2 && frame->r2 == 0 &&
        addr == POK_PARTITION_MODE_INIT_WARM) {
      const uint8_t pid = POK_CURRENT_THREAD.partition;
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
      return pok_threads[IDLE_THREAD].sp;
    }
#endif
    if (frame->r12 != 2 || frame->r2 != 0 ||
        addr != POK_PARTITION_MODE_NORMAL ||
        !(POK_CONFIG_SMALL_APEX_WORKER_MASK &
          (1u << POK_CURRENT_THREAD.partition)))
      break;
    current_sp = sp;
    frame->r0 = pok_partition_set_mode_current(POK_PARTITION_MODE_NORMAL);
    return current_sp;
#endif
#if defined(POK_NEEDS_THREAD_SLEEP) && defined(POK_NEEDS_SMALL_APEX_WORKER)
  case POK_SYSCALL_THREAD_PERIOD:
    if (frame->r12 != 2 || addr != 1 || frame->r2 != 0 ||
        !(POK_CONFIG_SMALL_APEX_WORKER_MASK &
          (1u << POK_CURRENT_THREAD.partition)))
      break;
    if (POK_CURRENT_THREAD.period == 0 ||
        POK_CURRENT_THREAD.period == INFINITE_TIME_VALUE) {
      result = POK_ERRNO_MODE;
      break;
    }
    current_sp = sp;
    frame->r0 = pok_sched_end_period();
    return current_sp;
#endif
#ifdef POK_CONFIG_SMALL_THREAD_SLEEP_MASK
  case POK_SYSCALL_THREAD_SLEEP:
    if (frame->r12 != 2 || frame->r2 != 0 ||
        !(POK_CONFIG_SMALL_THREAD_SLEEP_MASK &
          (1u << POK_CURRENT_THREAD.partition)))
      break;
    current_sp = sp;
    frame->r0 = POK_ERRNO_OK;
    pok_sched_lock_current_thread_timed(POK_GETTICK() + (uint64_t)addr * 1000);
    pok_sched_thread(TRUE);
    return current_sp;
#endif
  case POK_SYSCALL_GETTICK:
    if (frame->r12 != 2 || (addr & 7u) ||
        !contains(base + REGION_SIZE, REGION_SIZE, addr, sizeof(uint64_t)))
      result = POK_ERRNO_EINVAL;
    else {
      *(uint64_t *)addr = POK_GETTICK();
      result = POK_ERRNO_OK;
    }
    break;
#ifdef POK_NEEDS_SHUTDOWN
  case POK_SYSCALL_SHUTDOWN:
    if (frame->r12 != 0)
      result = POK_ERRNO_EINVAL;
    else if (POK_CONFIG_ARM_SHUTDOWN_MASK &
             (1u << POK_CURRENT_THREAD.partition))
      pok_shutdown();
    break;
#endif
  default:
    break;
  }
  frame->r0 = result;
  return sp;
}

static uint32_t make_context(uint32_t top, uint32_t entry, uint32_t arg1,
                             uint32_t arg2) {
  struct exception_frame *frame = (struct exception_frame *)(top & ~7u) - 1;
  memset(frame, 0, sizeof(*frame));
  frame->r0 = arg1;
  frame->r1 = arg2;
  frame->lr = (uint32_t)pok_arch_idle;
  frame->pc = entry & ~1u;
  frame->xpsr = 1u << 24; /* Thumb state */
  return (uint32_t)frame;
}

uint32_t pok_context_create(uint32_t id, uint32_t size, uint32_t entry) {
  (void)size;
  return make_context((uint32_t)_idlestack, entry, id, 0);
}

void pok_context_switch(uint32_t *old_sp, uint32_t new_sp) {
  *old_sp = current_sp;
  current_sp = new_sp;
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  if (POK_CURRENT_THREAD.apex_sem_pending)
    ((struct exception_frame *)new_sp)->r0 =
        pok_lockobj_complete_apex_sem_wait(POK_SCHED_CURRENT_THREAD);
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  if (pok_small_event_take_grant(POK_SCHED_CURRENT_THREAD))
    ((struct exception_frame *)new_sp)->r0 = POK_ERRNO_OK;
#endif
}

void pok_context_reset(uint32_t size, uint32_t addr) {
  /* Delayed start of secondary threads is outside this target's scope. */
  (void)size;
  (void)addr;
}

uint32_t pok_space_context_create(uint8_t id, uint32_t entry, uint8_t affinity,
                                  uint32_t stack, uint32_t arg1,
                                  uint32_t arg2) {
  (void)id;
  (void)affinity;
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  pok_small_event_clear_wait(pok_partitions[id].thread_index_low +
                             pok_partitions[id].thread_index - 1);
#endif
  return make_context(stack, entry, arg1, arg2);
}

void *pok_bsp_mem_alloc(size_t size) {
  static unsigned int slot;
  if (size != SLOT_SIZE || slot >= POK_CONFIG_NB_PARTITIONS || slot >= 3)
    pok_arm_fault();
  /* Keep in sync with the board's partition.lds. */
  unsigned int index = slot++;
#ifndef POK_ARM_RP2350
  if (index == 2)
    return (void *)0x10000000u; /* STM32 SRAM2. */
#endif
  return _partition_ram + SLOT_SIZE * index;
}

uint32_t pok_space_base_vaddr(uint32_t addr) { return addr; }

pok_ret_t pok_create_space(uint8_t id, uint32_t addr, uint32_t size) {
  (void)id;
  if ((addr & (REGION_SIZE - 1)) || size != SLOT_SIZE)
    pok_arm_fault();
  return POK_ERRNO_OK;
}

pok_ret_t pok_space_switch(uint8_t old, uint8_t next) {
  (void)old;
  (void)next;
  return POK_ERRNO_OK;
}

uint32_t pok_thread_stack_addr(uint8_t id, uint32_t local) {
  /* The core increments the partition thread index before allocating. */
  return pok_partitions[id].base_addr + pok_partitions[id].size -
         (local - 1) * pok_small_partition_stack_size(&pok_partitions[id]);
}

uint8_t multiprocessing_system;
uint8_t pok_get_proc_id(void) { return 0; }
void pok_end_ipi(void) {}
void pok_send_schedule_thread(uint8_t dest) { (void)dest; }
void pok_send_schedule_thread_other_processors(void) {}

void pok_division_by_zero_error(void) { __builtin_trap(); }
