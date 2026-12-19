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

#include <arinc653/process.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE worker_id;
static PROCESS_ID_TYPE peer_id;
static volatile bool_t peer_ran;

static void check(bool_t ok, const char *why) {
  if (!ok) {
    printf("[apex-process] %s\n", why);
    pok_shutdown();
  }
}

static void peer(void) {
  peer_ran = TRUE;
  STOP_SELF();
  check(FALSE, "STOP_SELF returned");
}

static void native_thread(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  SET_PRIORITY(worker_id, 12, &rc);
  check(rc == NO_ERROR, "SET_PRIORITY for sleeping peer");
  GET_PROCESS_STATUS(worker_id, &status, &rc);
  check(rc == NO_ERROR && status.CURRENT_PRIORITY == 12 &&
            status.ATTRIBUTES.BASE_PRIORITY == 10,
        "SET_PRIORITY did not preserve base priority");
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "sleeping APEX process is not WAITING");
  SUSPEND(peer_id, &rc);
  check(rc == NO_ERROR && !peer_ran, "suspend of ready aperiodic peer");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "suspended peer is not WAITING");
  RESUME(peer_id, &rc);
  check(rc == NO_ERROR, "resume of suspended aperiodic peer");
  pok_thread_stop_self();
}

static void worker(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_ID_TYPE id = -1;
  GET_MY_ID(&id, &rc);
  check(rc == NO_ERROR && id == worker_id, "GET_MY_ID returned a native ID");
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == RUNNING,
        "executing APEX process is not RUNNING");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK, "worker sleep");
  check(peer_ran, "resumed aperiodic peer did not execute");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "peer did not become DORMANT after STOP_SELF");
  peer_ran = FALSE;
  START(peer_id, &rc);
  check(rc == NO_ERROR, "restart peer before STOP");
  STOP(peer_id, &rc);
  check(rc == NO_ERROR, "stop ready aperiodic peer");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "peer did not become DORMANT after STOP");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK, "observer sleep");
  check(!peer_ran, "stopped peer executed");
  printf("[apex-process] Public process identity verified\n");
  pok_shutdown();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = native_thread, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK, "native create");

  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = worker,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "worker",
  };
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&process, &worker_id, &rc);
  check(rc == NO_ERROR, "APEX CREATE_PROCESS");
  PROCESS_ID_TYPE id = -1;
  GET_PROCESS_ID(&process.NAME, &id, &rc);
  check(rc == NO_ERROR && id == worker_id, "APEX GET_PROCESS_ID");
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(worker_id, &status, &rc);
  check(rc == NO_ERROR && status.ATTRIBUTES.BASE_PRIORITY == 10 &&
            status.ATTRIBUTES.NAME[0] == 'w',
        "APEX GET_PROCESS_STATUS attributes");
  check(status.ATTRIBUTES.DEADLINE == SOFT, "APEX status changed SOFT to HARD");
  check(status.PROCESS_STATE == DORMANT, "new APEX process is not DORMANT");
  START(worker_id, &rc);
  check(rc == NO_ERROR, "APEX START");
  PROCESS_ATTRIBUTE_TYPE observer_peer = {
      .ENTRY_POINT = peer,
      .BASE_PRIORITY = 3,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "peer",
  };
  CREATE_PROCESS(&observer_peer, &peer_id, &rc);
  check(rc == NO_ERROR, "create aperiodic peer");
  START(peer_id, &rc);
  check(rc == NO_ERROR, "start aperiodic peer");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
