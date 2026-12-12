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
#include <core/partition.h>
#include <core/sched.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <core/time.h>
#include <libc.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define SYST_CSR REG32(0xe000e010)
#define SYST_RVR REG32(0xe000e014)
#define SYST_CVR REG32(0xe000e018)
#define CORE_HZ 4000000u
#define TICK_HZ 1000u
#define SLOT_SIZE (32u * 1024u)

extern char _idlestack[], _partition_ram[];
static uint32_t current_sp;

_Static_assert(POK_CONFIG_NB_PROCESSORS == 1, "Cortex-M4 is single-core here");
_Static_assert(POK_CONFIG_NB_PARTITIONS <= 2, "Only two partition RAM slots");

static void exit_qemu(uint32_t status) {
  /* ARM semihosting SYS_EXIT_EXTENDED. */
  uint32_t block[] = {0x20026, status};
  register uint32_t r0 asm("r0") = 0x20;
  register uint32_t *r1 asm("r1") = block;
  asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
}

void pok_shutdown(void) {
  pok_arch_preempt_disable();
  exit_qemu(0);
  pok_arch_idle();
}

__attribute__((noreturn)) void pok_arm_fault(void) {
  static const char message[] = "POK Cortex-M4 fault\n";
  pok_cons_write(message, sizeof(message) - 1);
  exit_qemu(1);
  for (;;)
    asm volatile("wfi");
}

pok_ret_t pok_arch_init(void) {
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

void pok_arm_start_tick(void) { SYST_CSR = 7; } /* core clock, IRQ, enable */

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
  return current_sp;
}

struct exception_frame {
  uint32_t saved[8]; /* r4-r11 */
  uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr;
};

uint32_t pok_arm_syscall(uint32_t sp) {
  struct exception_frame *frame = (struct exception_frame *)sp;
  const uint8_t pid = POK_SCHED_CURRENT_PARTITION;
  const pok_syscall_info_t info = {
      .partition = pid, .base_addr = 0, .thread = POK_SCHED_CURRENT_THREAD};
  /* The libpok wrapper leaves r2-r3 untouched and puts arg4/5 in r4/r5. */
  const pok_syscall_args_t args = {.nargs = frame->r12,
                                   .arg1 = frame->r1,
                                   .arg2 = frame->r2,
                                   .arg3 = frame->r3,
                                   .arg4 = frame->saved[0],
                                   .arg5 = frame->saved[1]};
  current_sp = sp;
  frame->r0 = pok_core_syscall(frame->r0, &args, &info);
  return current_sp;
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
  return make_context(stack, entry, arg1, arg2);
}

void *pok_bsp_mem_alloc(size_t size) {
  static unsigned int slot;
  if (size != SLOT_SIZE || slot >= POK_CONFIG_NB_PARTITIONS)
    pok_arm_fault();
  return _partition_ram + SLOT_SIZE * slot++;
}

uint32_t pok_space_base_vaddr(uint32_t addr) { return addr; }

pok_ret_t pok_create_space(uint8_t id, uint32_t addr, uint32_t size) {
  (void)id;
  (void)addr;
  (void)size;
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
         (local - 1) * POK_USER_STACK_SIZE;
}

uint8_t multiprocessing_system;
uint8_t pok_get_proc_id(void) { return 0; }
void pok_end_ipi(void) {}
void pok_send_schedule_thread(uint8_t dest) { (void)dest; }
void pok_send_schedule_thread_other_processors(void) {}

void pok_division_by_zero_error(void) { __builtin_trap(); }
