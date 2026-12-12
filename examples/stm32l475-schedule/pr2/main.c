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

#include <core/syscall.h>
#include <libc/stdio.h>

/* SRAM1 and register addresses of this board/fixture. */
#define A_DATA 0x2000c000u
#define B_CODE 0x20010000u
#define KERNEL_RAM 0x20000000u
#define USART1_ISR 0x4001381cu

#if defined(POK_MPU_PROBE_XN)
/* A benign Thumb return instruction. Data must not be executable. */
static volatile uint16_t ram_instruction = 0x4770;
#endif

int main(void) {
  /* These go through SVC, and must be rejected without a CPU fault.
   * In particular, B does not inherit A's shutdown permission. */
  if (pok_syscall2(POK_SYSCALL_CONSWRITE, A_DATA, 1) != POK_ERRNO_EINVAL ||
      pok_syscall2(POK_SYSCALL_GETTICK, B_CODE, 0) != POK_ERRNO_EINVAL ||
      pok_syscall0(POK_SYSCALL_SHUTDOWN) != POK_ERRNO_EPERM) {
    printf("[schedule] syscall guard failed\n");
    for (;;)
      ;
  }
  printf("[schedule] B\n");

#if defined(POK_MPU_PROBE_PEER)
  (void)*(volatile uint32_t *)A_DATA;
#elif defined(POK_MPU_PROBE_KERNEL)
  (void)*(volatile uint32_t *)KERNEL_RAM;
#elif defined(POK_MPU_PROBE_MMIO)
  (void)*(volatile uint32_t *)USART1_ISR;
#elif defined(POK_MPU_PROBE_CODE)
  volatile uint32_t *code = (volatile uint32_t *)B_CODE;
  *code = *code;
#elif defined(POK_MPU_PROBE_XN)
  ((void (*)(void))((uint32_t)&ram_instruction | 1u))();
#endif

#if defined(POK_MPU_PROBE_PEER) || defined(POK_MPU_PROBE_KERNEL) ||            \
    defined(POK_MPU_PROBE_MMIO) || defined(POK_MPU_PROBE_CODE) ||              \
    defined(POK_MPU_PROBE_XN)
  printf("[schedule] forbidden access succeeded\n");
#endif
  for (;;)
    asm volatile("nop");
}
