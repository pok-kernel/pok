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
 *                                      Copyright (c) 2007-2025 POK team
 */

#include <bsp.h>
#include <core/sched.h>
#include <core/time.h>
#include <errno.h>

/* QEMU's 40p machine supplies a 100 MHz PowerPC time base. */
#define TIMEBASE_HZ 100000000U
#define TICK_NS (1000000000U / POK_TIMER_QUANTUM)

/* Last time when decr was set.  */
static unsigned long long time_last;

/* Decrementer optimal value.  */
static unsigned int time_inter;

/* Correctly get time base - handle carry.  */
static inline unsigned long long get_ppc_tb(void) {
  unsigned int u;
  unsigned int l;
  unsigned int u1;

  asm volatile("1:\n\t"
               "mftbu %0\n\t"
               "mftb  %1\n\t"
               "mftbu %2\n\t"
               "cmpw  %2,%0\n\t"
               "bne   1b\n"
               : "=r"(u), "=r"(l), "=r"(u1));
  return (((unsigned long long)u) << 32) | l;
}

/* Compute new value for the decrementer.  If the value is in the future,
   sets the decrementer else returns an error.  */
static int pok_arch_set_decr(void) {
  unsigned long long time_new = time_last + time_inter;
  unsigned long long time_cur = get_ppc_tb();
  int delta = time_new - time_cur;

  time_last = time_new;

  if (delta < 0) {
    return POK_ERRNO_EINVAL;
  } else {
    asm volatile("mtdec %0" : : "r"(delta));
    return POK_ERRNO_OK;
  }
}

/* Called by the interrupt handled.  */
void pok_arch_decr_int(void) {
  int err;

  do {
    err = pok_arch_set_decr();

    pok_tick_counter += TICK_NS;
  } while (err != POK_ERRNO_OK);

  pok_global_sched();
}

pok_ret_t pok_bsp_time_init() {
  time_inter = TIMEBASE_HZ / POK_TIMER_QUANTUM;
  time_last = get_ppc_tb();
  /* Arm the first tick unconditionally. If the host pauses this vCPU
     after the time-base read, the first absolute deadline may already
     have passed. With no interrupt armed yet, rejecting that deadline
     would leave the scheduler waiting for the reset decrementer to wrap.
     The first interrupt will account for any elapsed ticks. */
  asm volatile("mtdec %0" : : "r"(time_inter));

  return (POK_ERRNO_OK);
}
