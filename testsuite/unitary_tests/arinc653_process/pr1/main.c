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
#include <arinc653/time.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE worker_id;
static PROCESS_ID_TYPE peer_id;
static PROCESS_ID_TYPE sleep_stop_id;
static PROCESS_ID_TYPE sleep_resume_id;
static volatile bool_t peer_ran;
static volatile bool_t peer_should_sleep;
static volatile bool_t peer_entered_sleep;

static PROCESS_ID_TYPE delayed_id;
static volatile bool_t delayed_ran;
static SYSTEM_TIME_TYPE delayed_release;

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check(bool_t ok, const char *why) {
  if (!ok) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void peer(void) {
  if (peer_should_sleep) {
    peer_entered_sleep = TRUE;
    check(pok_thread_sleep(100000) == POK_ERRNO_OK, "peer sleep");
  }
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

static void start_sleeping_peer(PROCESS_ID_TYPE sleeper) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  peer_should_sleep = TRUE;
  peer_entered_sleep = FALSE;
  peer_ran = FALSE;
  START(sleeper, &rc);
  check(rc == NO_ERROR, "start sleeping peer");
  check(pok_thread_sleep(15000) == POK_ERRNO_OK, "observer let peer sleep");
  GET_PROCESS_STATUS(sleeper, &status, &rc);
  check(rc == NO_ERROR && peer_entered_sleep && !peer_ran &&
            status.PROCESS_STATE == WAITING,
        "peer has not entered timer sleep");
}

static void check_sleeping_peer_lifecycle(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  start_sleeping_peer(sleep_stop_id);
  SUSPEND(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a sleeping aperiodic peer");
  RESUME(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "RESUME rejected a suspended sleeper");
  GET_PROCESS_STATUS(sleep_stop_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "RESUME canceled a still-pending sleep");
  STOP(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "STOP rejected a sleeping aperiodic peer");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK, "wait past stopped deadline");
  GET_PROCESS_STATUS(sleep_stop_id, &status, &rc);
  check(rc == NO_ERROR && !peer_ran && status.PROCESS_STATE == DORMANT,
        "stopped sleeper woke at its old deadline");

  start_sleeping_peer(sleep_resume_id);
  SUSPEND(sleep_resume_id, &rc);
  check(rc == NO_ERROR, "suspend sleeper until after deadline");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK,
        "wait past suspended deadline");
  GET_PROCESS_STATUS(sleep_resume_id, &status, &rc);
  check(rc == NO_ERROR && !peer_ran && status.PROCESS_STATE == WAITING,
        "suspended peer ran when only its sleep expired");
  RESUME(sleep_resume_id, &rc);
  check(rc == NO_ERROR, "resume sleeper after deadline");
  check(pok_thread_sleep(15000) == POK_ERRNO_OK,
        "observer let resumed peer run");
  check(peer_ran, "resumed sleeper did not run after expiry");
}

static void delayed_peer(void) {
  RETURN_CODE_TYPE rc;
  GET_TIME(&delayed_release, &rc);
  check(rc == NO_ERROR, "delayed peer clock");
  delayed_ran = TRUE;
  STOP_SELF();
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
  check_sleeping_peer_lifecycle();
  SYSTEM_TIME_TYPE before;
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "delayed start clock");
  DELAYED_START(delayed_id, 2000000, &rc);
  check(rc == NO_ERROR, "positive delayed start");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK,
        "delayed start observer sleep");
  check(delayed_ran, "2 ms delayed peer did not execute");
  check(delayed_release - before >= 2000000 &&
            delayed_release - before < 20000000,
        "delayed start used incorrect time units");
  START(peer_id, &rc);
  check(rc == NO_ERROR, "restart dormant peer");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK,
        "observer let restarted peer run");
  check(peer_ran, "restarted peer did not enter its entry point");
  printf("[apex-process] Public process identity verified\n");
  finish();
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
  observer_peer.NAME[0] = 's';
  CREATE_PROCESS(&observer_peer, &sleep_stop_id, &rc);
  check(rc == NO_ERROR, "create timer stop peer");
  observer_peer.NAME[0] = 'r';
  CREATE_PROCESS(&observer_peer, &sleep_resume_id, &rc);
  check(rc == NO_ERROR, "create timer resume peer");
  process.ENTRY_POINT = delayed_peer;
  process.BASE_PRIORITY = 12;
  process.NAME[0] = 'd';
  CREATE_PROCESS(&process, &delayed_id, &rc);
  check(rc == NO_ERROR, "create delayed peer");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
