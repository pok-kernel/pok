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

static void peer(void) {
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
  PROCESS_ATTRIBUTE_TYPE late = {
      .ENTRY_POINT = controller,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = 2048,
      .DEADLINE = SOFT,
      .NAME = "late",
  };
  PROCESS_ID_TYPE rejected_id = -1;
  CREATE_PROCESS(&late, &rejected_id, &rc);
  if (rc != INVALID_MODE || rejected_id != -1)
    goto failed;
  PROCESS_ID_TYPE self;
  GET_MY_ID(&self, &rc);
  if (rc != NO_ERROR)
    goto failed;
  STOP(self, &rc);
  if (rc != INVALID_PARAM)
    goto failed;
  START(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(READY))
    goto failed;
  SUSPEND(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(WAITING))
    goto failed;
  SUSPEND(peer_id, &rc);
  if (rc != NO_ACTION)
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || peer_runs != 0)
    goto failed;
  RESUME(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(READY))
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || peer_runs != 1 || !peer_state(DORMANT))
    goto failed;
  START(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(READY))
    goto failed;
  STOP(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(DORMANT))
    goto failed;
  STOP(peer_id, &rc);
  if (rc != NO_ACTION)
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || peer_runs != 1)
    goto failed;
  START(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(READY))
    goto failed;
  SUSPEND(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(WAITING))
    goto failed;
  STOP(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(DORMANT))
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || peer_runs != 1)
    goto failed;
  START(peer_id, &rc);
  if (rc != NO_ERROR || !peer_state(READY))
    goto failed;
  TIMED_WAIT(0, &rc);
  if (rc != NO_ERROR || peer_runs != 1 || !peer_state(READY))
    goto failed;
  SET_PRIORITY(peer_id, 10, &rc);
  if (rc != NO_ERROR || peer_runs != 1)
    goto failed;
  TIMED_WAIT(0, &rc);
  if (rc != NO_ERROR || peer_runs != 2 || !peer_state(DORMANT))
    goto failed;
  printf("[apex-process] Ready-peer suspend, resume and stop verified\n");
  pok_shutdown();
failed:
  printf("[apex-process] FAILED: ready-peer control\n");
  for (;;)
    asm volatile("nop");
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
