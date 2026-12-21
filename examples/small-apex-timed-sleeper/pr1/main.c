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

static PROCESS_ID_TYPE peer_id;
static volatile unsigned int peer_runs;

static volatile bool_t entered;
static bool_t long_wait;
static const SYSTEM_TIME_TYPE sleep_ns = 12000000;

static void peer(void) {
  RETURN_CODE_TYPE rc;
  entered = TRUE;
  TIMED_WAIT(long_wait ? 4294967296001LL : sleep_ns, &rc);
  if (rc == NO_ERROR)
    ++peer_runs;
  STOP_SELF();
  for (;;)
    asm volatile("nop");
}

static bool_t peer_state(PROCESS_STATE_TYPE state) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  return rc == NO_ERROR && status.PROCESS_STATE == state;
}

static void controller(void) {
  RETURN_CODE_TYPE rc;
  for (unsigned int attempt = 0; attempt < 2; ++attempt) {
    entered = FALSE;
    START(peer_id, &rc);
    if (rc != NO_ERROR)
      goto failed;
    TIMED_WAIT(3000000, &rc);
    if (rc != NO_ERROR || !entered || peer_runs || !peer_state(WAITING))
      goto failed;
    RESUME(peer_id, &rc);
    if (rc != NO_ACTION || !peer_state(WAITING))
      goto failed;
    SUSPEND(peer_id, &rc);
    if (rc != NO_ERROR)
      goto failed;
    if (!attempt) {
      RESUME(peer_id, &rc);
      if (rc != NO_ERROR || !peer_state(WAITING))
        goto failed;
      STOP(peer_id, &rc);
      if (rc != NO_ERROR || !peer_state(DORMANT))
        goto failed;
    }
    TIMED_WAIT(2 * sleep_ns, &rc);
    if (rc != NO_ERROR || peer_runs || !peer_state(attempt ? WAITING : DORMANT))
      goto failed;
    if (attempt) {
      RESUME(peer_id, &rc);
      if (rc != NO_ERROR)
        goto failed;
      TIMED_WAIT(3000000, &rc);
      if (rc != NO_ERROR || peer_runs != 1 || !peer_state(DORMANT))
        goto failed;
    }
  }
  TIMED_WAIT(0x7fffffffffffffffLL, &rc);
  if (rc != INVALID_PARAM)
    goto failed;
  long_wait = TRUE;
  entered = FALSE;
  START(peer_id, &rc);
  if (rc != NO_ERROR)
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || !entered || peer_runs != 1 || !peer_state(WAITING))
    goto failed;
  STOP(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(DORMANT))
    goto failed;
  printf("[apex-process] Timed sleeper cancellation and resume verified\n");
  pok_shutdown();
failed:
  printf("[apex-process] FAILED: timed sleeper lifecycle\n");
  pok_shutdown();
}

int main(void) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = controller,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = "controller",
  };
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = peer;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 'p';
  CREATE_PROCESS(&attr, &peer_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
