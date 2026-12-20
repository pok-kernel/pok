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

#ifdef POK_NEEDS_ARINC653_PARTITION
#include "../../apex-partition-check.h"
#endif
#include "../../../testsuite/unitary_tests/apex-clock-check.h"
#include <core/shutdown.h>
#include <libc/stdio.h>
#ifdef POK_NEEDS_ARINC653_PROCESS
#include "../../../testsuite/unitary_tests/apex-timed-wait-check.h"
#endif

static volatile unsigned int initialized = 23;
static volatile unsigned int zeroed;

static int run_schedule(void) {
  pok_time_t now;
  if (initialized != 23 || zeroed != 0)
    return 1;
  zeroed = 42;
  printf("[schedule] A\n");
#ifdef POK_SMALL_PERIODIC_TEST
  if (!apex_periodic_release_checks()) {
    printf("Unexpected periodic release spacing\n");
    return 1;
  }
#endif
  /* Keep A runnable; the kernel must preempt it to run B, then resume A. */
#ifdef POK_RESTART_TEST
  const pok_time_t finish = 41000000;
  bool_t saw_next_slot = FALSE;
#else
  const pok_time_t finish = 21000000;
#endif
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return 1;
#ifdef POK_RESTART_TEST
    if (!saw_next_slot && now >= 20000000 && now < 30000000) {
      saw_next_slot = TRUE;
      printf("[schedule] A continued\n");
    }
#endif
  } while (now < finish);
  if (initialized != 23 || zeroed != 42)
    return 1;
#ifdef POK_NEEDS_ARINC653_PARTITION
#ifdef POK_AADL_SCHEDULE_TEST
  const SYSTEM_TIME_TYPE duration = 12000000;
#else
  const SYSTEM_TIME_TYPE duration = 10000000;
#endif
  if (!apex_first_partition_status(duration)) {
    printf("Unexpected APEX partition status\n");
    return 1;
  }
#endif
  if (!apex_clock_matches_native(now)) {
    printf("[schedule] APEX GET_TIME disagrees with the native clock\n");
    return 1;
  }
  printf("[schedule] A resumed\n");
  pok_shutdown();
  return 0;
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
