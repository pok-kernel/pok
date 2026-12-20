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
#include <core/time.h>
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

#ifdef POK_RESTART_TEST
static volatile unsigned int initialized = 23;
static volatile unsigned int zeroed;
#endif

int main(void) {
  /* B is not configured for thread sleep, even when A is. */
  if (pok_syscall2(POK_SYSCALL_THREAD_SLEEP, 1, 0) != POK_ERRNO_EPERM)
    return 1;

  /* These go through SVC, and must be rejected without a CPU fault.
   * In particular, B does not inherit A's shutdown permission. */
  if (pok_syscall2(POK_SYSCALL_CONSWRITE, A_DATA, 1) != POK_ERRNO_EINVAL ||
      pok_syscall2(POK_SYSCALL_GETTICK, B_CODE, 0) != POK_ERRNO_EINVAL ||
      pok_syscall0(POK_SYSCALL_SHUTDOWN) != POK_ERRNO_EPERM) {
    printf("[schedule] syscall guard failed\n");
    for (;;)
      ;
  }
#ifdef POK_RESTART_TEST
  pok_time_t now;
  if (pok_time_gettick(&now) != POK_ERRNO_OK || initialized != 23 ||
      zeroed != 0)
    return 1;
  if (now >= 30000000 && now < 40000000) {
    printf("[schedule] B restarted cold\n");
    for (;;)
      asm volatile("nop");
  }
  if (now < 10000000 || now >= 20000000)
    return 1;
  initialized = 99;
  zeroed = 42;
#endif
#ifdef POK_AADL_SCHEDULE_TEST
  /* The handwritten YAML starts B at 10 ms; the AADL model starts it
   * at 12 ms. Check the actual guest tick, not only the console order. */
  pok_time_t aadl_tick;
  if (pok_time_gettick(&aadl_tick) != POK_ERRNO_OK || aadl_tick != 12000000)
    return 1;
#endif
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
#elif defined(POK_MPU_PROBE_USAGE)
  asm volatile("udf #0");
#endif

#ifdef POK_RESTART_TEST
  printf("[schedule] forbidden access succeeded\n");
#endif
  for (;;)
    asm volatile("nop");
}
