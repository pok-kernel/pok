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

#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

static SYSTEM_TIME_TYPE before_normal, before_peer;
static PROCESS_ID_TYPE startup_id, peer_id, overflow_id;
static bool_t peer_armed;
static const SYSTEM_TIME_TYPE delay = 5000000;
#ifdef POK_APEX_PERIODIC_START_TEST
static SYSTEM_TIME_TYPE expected_periodic_release;

static SYSTEM_TIME_TYPE marked_release_after(SYSTEM_TIME_TYPE now) {
  const SYSTEM_TIME_TYPE frame = 40000000;
  const SYSTEM_TIME_TYPE marked = 20000000;
  SYSTEM_TIME_TYPE phase = now;
  while (phase >= frame)
    phase -= frame;
  return now - phase + marked + delay + (phase >= marked ? frame : 0);
}
#endif
#ifdef POK_APEX_RESTART_DELAY_TEST
static volatile unsigned int entries;
#endif

static void normal_peer(void) {
  if (!peer_armed) {
    printf("[apex-process] FAILED: canceled release ran\n");
    return;
  }
  SYSTEM_TIME_TYPE now;
  RETURN_CODE_TYPE rc;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR || now < before_peer + delay)
    return;
#ifdef POK_APEX_RESTART_DELAY_TEST
  if (++entries == 1) {
    STOP_SELF();
    printf("[apex-process] FAILED: STOP_SELF returned\n");
    for (;;)
      asm volatile("nop");
  }
  if (entries != 2)
    return;
  printf("[apex-process] Delayed restart reentered the stopped worker\n");
#endif
  printf("[apex-process] Normal DELAYED_START honored its release time\n");
#ifdef POK_APEX_PERIODIC_START_TEST
  if (now < expected_periodic_release ||
      now - expected_periodic_release >= 8000000)
    return;
  const SYSTEM_TIME_TYPE first = now;
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR)
    return;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR || now < first + 79000000)
    return;
  printf("[apex-process] Periodic release after DELAYED_START verified\n");
#else
  /* The controller is sleeping while this peer completes its checks. */
  STOP(startup_id, &rc);
  if (rc != NO_ERROR)
    return;
  const SYSTEM_TIME_TYPE wide_delay = 4294967296001LL;
  SYSTEM_TIME_TYPE before, after;
  GET_TIME(&before, &rc);
  if (rc != NO_ERROR)
    return;
  DELAYED_START(startup_id, wide_delay, &rc);
  if (rc != NO_ERROR)
    return;
  GET_TIME(&after, &rc);
  if (rc != NO_ERROR)
    return;
  PROCESS_STATUS_TYPE waiting;
  GET_PROCESS_STATUS(startup_id, &waiting, &rc);
  if (rc != NO_ERROR || waiting.PROCESS_STATE != WAITING ||
      waiting.DEADLINE_TIME < before + wide_delay + 20000000 ||
      waiting.DEADLINE_TIME > after + wide_delay + 20000000)
    return;
#endif
  pok_shutdown();
}

static void delayed_worker(void) {
  SYSTEM_TIME_TYPE now;
  RETURN_CODE_TYPE rc;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR || now < before_normal + delay)
    return;
#ifdef POK_APEX_PERIODIC_START_TEST
  const SYSTEM_TIME_TYPE startup_release = marked_release_after(before_normal);
  if (now < startup_release || now - startup_release >= 8000000)
    return;
#endif
#ifndef POK_APEX_PERIODIC_START_TEST
  PROCESS_STATUS_TYPE startup;
  GET_PROCESS_STATUS(startup_id, &startup, &rc);
  if (rc != NO_ERROR ||
      startup.DEADLINE_TIME < before_normal + delay + 20000000 ||
      startup.DEADLINE_TIME > now + 20000000)
    return;
#endif
  printf("[apex-process] Startup DELAYED_START honored its release time\n");
  START(overflow_id, &rc);
  if (rc != INVALID_CONFIG)
    return;
  DELAYED_START(overflow_id, delay, &rc);
  if (rc != INVALID_CONFIG)
    return;
  DELAYED_START(overflow_id, 4294967296001LL, &rc);
  if (rc != INVALID_CONFIG)
    return;
  PROCESS_STATUS_TYPE rejected;
  GET_PROCESS_STATUS(overflow_id, &rejected, &rc);
  if (rc != NO_ERROR || rejected.PROCESS_STATE != DORMANT)
    return;
#ifdef POK_APEX_PERIODIC_START_TEST
  DELAYED_START(peer_id, 80000000, &rc);
  if (rc != INVALID_PARAM)
    return;
#endif

  SYSTEM_TIME_TYPE canceled_at;
  GET_TIME(&canceled_at, &rc);
  if (rc != NO_ERROR)
    return;
  DELAYED_START(peer_id, delay, &rc);
  if (rc != NO_ERROR)
    return;
  RESUME(peer_id, &rc);
#ifdef POK_APEX_PERIODIC_START_TEST
  if (rc != INVALID_MODE)
#else
  if (rc != NO_ACTION)
#endif
    return;
  SUSPEND(peer_id, &rc);
#ifdef POK_APEX_PERIODIC_START_TEST
  if (rc != INVALID_MODE)
    return;
#else
  if (rc != NO_ERROR)
    return;
  SUSPEND(peer_id, &rc);
  if (rc != NO_ACTION)
    return;
  RESUME(peer_id, &rc);
  if (rc != NO_ERROR)
    return;
  PROCESS_STATUS_TYPE pending;
  GET_PROCESS_STATUS(peer_id, &pending, &rc);
  if (rc != NO_ERROR || pending.PROCESS_STATE != WAITING)
    return;
#endif
  STOP(peer_id, &rc);
  if (rc != NO_ERROR)
    return;
#ifdef POK_APEX_PERIODIC_START_TEST
  TIMED_WAIT(marked_release_after(canceled_at) - canceled_at + delay, &rc);
#else
  TIMED_WAIT(2 * delay, &rc);
#endif
  if (rc != NO_ERROR)
    return;
  PROCESS_STATUS_TYPE canceled;
  GET_PROCESS_STATUS(peer_id, &canceled, &rc);
  if (rc != NO_ERROR || canceled.PROCESS_STATE != DORMANT)
    return;
  STOP(peer_id, &rc);
  if (rc != NO_ACTION)
    return;

  GET_TIME(&before_peer, &rc);
  if (rc != NO_ERROR)
    return;
#ifdef POK_APEX_PERIODIC_START_TEST
  expected_periodic_release = marked_release_after(before_peer);
#endif
  peer_armed = TRUE;
  DELAYED_START(peer_id, delay, &rc);
  if (rc != NO_ERROR)
    return;
#ifdef POK_APEX_RESTART_DELAY_TEST
  TIMED_WAIT(2 * delay, &rc);
  if (rc != NO_ERROR || entries != 1)
    return;
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != DORMANT)
    return;
  GET_TIME(&before_peer, &rc);
  if (rc != NO_ERROR)
    return;
  DELAYED_START(peer_id, delay, &rc);
  if (rc != NO_ERROR)
    return;
  peer_armed = FALSE;
  SUSPEND(peer_id, &rc);
  if (rc != NO_ERROR)
    return;
  TIMED_WAIT(2 * delay, &rc);
  if (rc != NO_ERROR || entries != 1)
    return;
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
    return;
  peer_armed = TRUE;
  RESUME(peer_id, &rc);
  if (rc != NO_ERROR)
    return;
#endif
#ifdef POK_APEX_PERIODIC_START_TEST
  TIMED_WAIT(expected_periodic_release - before_peer + 110000000, &rc);
#else
  TIMED_WAIT(3 * delay, &rc);
#endif
  printf("[apex-process] FAILED: delayed peer did not run\n");
  for (;;)
    asm volatile("nop");
}

int main(void) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = delayed_worker,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 1536,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = 20000000,
      .NAME = "delayed",
  };
  RETURN_CODE_TYPE rc;
#ifdef POK_APEX_PERIODIC_START_TEST
  PARTITION_STATUS_TYPE partition;
  GET_PARTITION_STATUS(&partition, &rc);
  if (rc != NO_ERROR || partition.PERIOD != 40000000 ||
      partition.DURATION != 40000000)
    return 1;
#endif
#ifdef POK_APEX_PERIODIC_START_TEST
  attr.PERIOD = 80000000;
#endif
  static const SYSTEM_TIME_TYPE invalid_times[][2] = {
      {-2, INFINITE_TIME_VALUE},
      {INFINITE_TIME_VALUE, -2},
      {400000000, 400000001},
  };
  for (unsigned int i = 0; i < sizeof(invalid_times) / sizeof(invalid_times[0]);
       ++i) {
    PROCESS_ATTRIBUTE_TYPE bad = attr;
    bad.PERIOD = invalid_times[i][0];
    bad.TIME_CAPACITY = invalid_times[i][1];
    PROCESS_ID_TYPE rejected_id = -1;
    CREATE_PROCESS(&bad, &rejected_id, &rc);
    if (rc != INVALID_PARAM || rejected_id != -1)
      return 1;
  }
  static const STACK_SIZE_TYPE invalid_stacks[] = {0, 0xffffffffu};
  for (unsigned int i = 0;
       i < sizeof(invalid_stacks) / sizeof(invalid_stacks[0]); ++i) {
    PROCESS_ATTRIBUTE_TYPE bad = attr;
    bad.STACK_SIZE = invalid_stacks[i];
    PROCESS_ID_TYPE rejected_id = -1;
    CREATE_PROCESS(&bad, &rejected_id, &rc);
    if (rc != INVALID_PARAM || rejected_id != -1)
      return 1;
  }
  CREATE_PROCESS(&attr, &startup_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_STATUS_TYPE initial;
  GET_PROCESS_STATUS(startup_id, &initial, &rc);
  if (rc != NO_ERROR || initial.PROCESS_STATE != DORMANT ||
      initial.ATTRIBUTES.STACK_SIZE != attr.STACK_SIZE)
    return 1;
  START(0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(startup_id + 1, delay, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(startup_id, -1, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(startup_id, delay, &rc);
  if (rc != NO_ERROR)
    return 1;
  DELAYED_START(startup_id, delay, &rc);
  if (rc != NO_ACTION)
    return 1;
  attr.ENTRY_POINT = normal_peer;
  attr.NAME[0] = 'n';
  attr.TIME_CAPACITY = INFINITE_TIME_VALUE;
#ifdef POK_APEX_PERIODIC_START_TEST
  attr.PERIOD = 80000001;
  attr.TIME_CAPACITY = 2000000;
  PROCESS_ID_TYPE nonmultiple = -1;
  CREATE_PROCESS(&attr, &nonmultiple, &rc);
  if (rc != INVALID_CONFIG || nonmultiple != -1)
    return 1;
  attr.PERIOD = 80000000;
#endif
  attr.BASE_PRIORITY = 20;
  CREATE_PROCESS(&attr, &peer_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.PERIOD = INFINITE_TIME_VALUE;
  attr.TIME_CAPACITY = 0x7fffffffffffffffLL;
  attr.NAME[0] = 'o';
  CREATE_PROCESS(&attr, &overflow_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  DELAYED_START(overflow_id, delay, &rc);
  if (rc != NO_ERROR)
    return 1;
  STOP(overflow_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_STATUS_TYPE canceled;
  GET_PROCESS_STATUS(overflow_id, &canceled, &rc);
  if (rc != NO_ERROR || canceled.PROCESS_STATE != DORMANT)
    return 1;
  STOP(overflow_id, &rc);
  if (rc != NO_ACTION)
    return 1;
  GET_TIME(&before_normal, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
