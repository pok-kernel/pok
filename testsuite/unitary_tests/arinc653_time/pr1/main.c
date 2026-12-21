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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include "../../apex-clock-check.h"
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static volatile unsigned yield_stage;

static void first_peer(void) {
  RETURN_CODE_TYPE rc;
  if (yield_stage != 1) {
    printf("[apex-time] First peer ran out of turn\n");
    finish();
  }
  yield_stage = 2;
  TIMED_WAIT(0, &rc);
  if (rc != NO_ERROR || yield_stage < 3) {
    printf("[apex-time] Second peer did not run before first peer resumed\n");
    finish();
  }
  pok_thread_stop_self();
}

static void second_peer(void) {
  if (yield_stage != 2) {
    printf("[apex-time] Second peer ran out of turn\n");
    finish();
  }
  yield_stage = 3;
  pok_thread_stop_self();
}

static void check_wait(void) {
  RETURN_CODE_TYPE rc;
  SYSTEM_TIME_TYPE before, after;
  const SYSTEM_TIME_TYPE delay = 20000001;

  yield_stage = 1;
  TIMED_WAIT(0, &rc);
  if (rc != NO_ERROR || yield_stage != 3) {
    printf("[apex-time] Zero-delay wait resumed before both ready peers ran\n");
    finish();
  }

  pok_time_t native_before;
  if (pok_time_gettick(&native_before) != POK_ERRNO_OK ||
      !apex_clock_matches_native(native_before)) {
    printf("[apex-time] APEX GET_TIME disagrees with the native clock\n");
    finish();
  }

  const SYSTEM_TIME_TYPE rejected[] = {-1, -2};
  for (unsigned i = 0; i < sizeof(rejected) / sizeof(rejected[0]); ++i) {
    TIMED_WAIT(rejected[i], &rc);
    if (rc != INVALID_PARAM) {
      printf("[apex-time] Invalid TIMED_WAIT returned %d\n", rc);
      finish();
    }
  }

  GET_TIME(&before, &rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] Initial GET_TIME failed: %d\n", rc);
    finish();
  }
  TIMED_WAIT(delay, &rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] TIMED_WAIT failed: %d\n", rc);
    finish();
  }
  GET_TIME(&after, &rc);
  if (rc != NO_ERROR || after - before < delay) {
    printf("[apex-time] TIMED_WAIT returned before the requested delay\n");
    finish();
  }
  TIMED_WAIT(0x7fffffffffffffffLL, &rc);
  if (rc != INVALID_PARAM) {
    printf("[apex-time] Overflowing TIMED_WAIT returned %d\n", rc);
    finish();
  }
  printf("[apex-time] APEX timed wait completed\n");
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_MODE) {
    printf("[apex-time] Aperiodic PERIODIC_WAIT returned %d\n", rc);
    finish();
  }
  pok_thread_stop_self();
}

static void check_period(void) {
  RETURN_CODE_TYPE rc;
  SYSTEM_TIME_TYPE before, after;
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] First PERIODIC_WAIT failed: %d\n", rc);
    finish();
  }
  GET_TIME(&before, &rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] Periodic GET_TIME failed\n");
    finish();
  }
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] Second PERIODIC_WAIT failed: %d\n", rc);
    finish();
  }
  GET_TIME(&after, &rc);
  if (rc != NO_ERROR || after - before < 99000000) {
    printf("[apex-time] PERIODIC_WAIT returned before the next release\n");
    finish();
  }
  printf("[apex-time] APEX periodic and aperiodic waits checked\n");
  finish();
}

int main(void) {
  uint32_t thread;
  pok_thread_attr_t attr = {
      .priority = 10, .entry = check_wait, .period = INFINITE_TIME_VALUE};
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-time] Thread creation failed\n");
    finish();
  }
  attr = (pok_thread_attr_t){
      .priority = 10, .entry = first_peer, .period = INFINITE_TIME_VALUE};
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-time] Equal-priority peer creation failed\n");
    finish();
  }
  attr.entry = second_peer;
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-time] Second equal-priority peer creation failed\n");
    finish();
  }
  attr = (pok_thread_attr_t){
      .priority = 9, .entry = check_period, .period = 100000000};
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-time] Periodic thread creation failed\n");
    finish();
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
