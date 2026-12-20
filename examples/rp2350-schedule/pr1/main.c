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

#include "../../../testsuite/unitary_tests/apex-clock-check.h"
#include "../../apex-partition-check.h"
#include <libc/stdio.h>
#ifdef POK_NEEDS_ARINC653_PROCESS
#include "../../../testsuite/unitary_tests/apex-timed-wait-check.h"
#endif

static int run_schedule(void) {
  pok_time_t now;
  printf("[rp2350] A\n");
#ifdef POK_SMALL_PERIODIC_TEST
  if (!apex_periodic_release_checks()) {
    printf("Unexpected periodic release spacing\n");
    return 1;
  }
#endif
  /* Remain runnable across B's slot, then confirm that A was resumed. */
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return 1;
  } while (now < 21000000);
  if (!apex_first_partition_status(10000000)) {
    printf("Unexpected APEX partition status\n");
    return 1;
  }
  if (!apex_clock_matches_native(now)) {
    printf("[rp2350] APEX GET_TIME disagrees with the native clock\n");
    return 1;
  }
  printf("[rp2350] A resumed\n");
  for (;;)
    asm volatile("nop");
}

#ifdef POK_NEEDS_ARINC653_PROCESS

#include "../../apex-worker-check.h"

static void worker(void) {
  if (!apex_timed_wait_checks()) {
    printf("Unexpected APEX TIMED_WAIT behavior\n");
    for (;;)
      asm volatile("nop");
  }
  (void)run_schedule();
  for (;;)
    asm volatile("nop");
}

#if defined(POK_SMALL_EVENT_TEST)
#include "../../apex-small-event-check.h"
int main(void) { return apex_run_three_slots(worker); }
#elif defined(POK_SMALL_THREE_SLOT_TEST)
#include "../../apex-three-slot-check.h"
int main(void) { return apex_run_three_slots(worker); }
#else
int main(void) { return apex_run_worker(worker); }
#endif
#else
int main(void) { return run_schedule(); }
#endif
