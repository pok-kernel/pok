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
static PROCESS_ID_TYPE peer_id;
static const SYSTEM_TIME_TYPE delay = 5000000;
#ifdef POK_APEX_RESTART_DELAY_TEST
static volatile unsigned int entries;
#endif

static void normal_peer(void) {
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
  const SYSTEM_TIME_TYPE first = now;
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR)
    return;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR || now < first + 7000000)
    return;
  printf("[apex-process] Periodic release after DELAYED_START verified\n");
#endif
  pok_shutdown();
}

static void delayed_worker(void) {
  SYSTEM_TIME_TYPE now;
  RETURN_CODE_TYPE rc;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR || now < before_normal + delay)
    return;
  printf("[apex-process] Startup DELAYED_START honored its release time\n");
  GET_TIME(&before_peer, &rc);
  if (rc != NO_ERROR)
    return;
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
#endif
  TIMED_WAIT(3 * delay, &rc);
  printf("[apex-process] FAILED: delayed peer did not run\n");
  for (;;)
    asm volatile("nop");
}

int main(void) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = delayed_worker,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = "delayed",
  };
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(id + 1, delay, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(id, -1, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DELAYED_START(id, delay, &rc);
  if (rc != NO_ERROR)
    return 1;
  DELAYED_START(id, delay, &rc);
  if (rc != NO_ACTION)
    return 1;
  attr.ENTRY_POINT = normal_peer;
#ifdef POK_APEX_PERIODIC_START_TEST
  attr.PERIOD = 8000000;
  attr.TIME_CAPACITY = 2000000;
#endif
  attr.BASE_PRIORITY = 20;
  attr.NAME[0] = 'n';
  CREATE_PROCESS(&attr, &peer_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  GET_TIME(&before_normal, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
