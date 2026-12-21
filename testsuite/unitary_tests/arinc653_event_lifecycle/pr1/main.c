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

#include <arinc653/event.h>
#include <arinc653/process.h>
#ifdef POK_SMALL_EVENT_REFERENCE
#include <arinc653/partition.h>
#endif
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_arinc653_events_names[] = {"test", "late"};
static EVENT_ID_TYPE event;
static PROCESS_ID_TYPE peers[4];
static SYSTEM_TIME_TYPE timeout;
static RETURN_CODE_TYPE expected_result;
static volatile bool_t waiting, ran;

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  waiting = TRUE;
  WAIT_EVENT(event, timeout, &rc);
  check(rc == expected_result, "event waiter returned wrong result");
  ran = TRUE;
  STOP_SELF();
}

static void check_event_status(EVENT_STATE_TYPE state,
                               WAITING_RANGE_TYPE count) {
  EVENT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_EVENT_STATUS(event, &status, &rc);
  check(rc == NO_ERROR && status.EVENT_STATE == state &&
            status.WAITING_PROCESSES == count,
        "GET_EVENT_STATUS snapshot");
}

static void start_waiter(PROCESS_ID_TYPE peer, SYSTEM_TIME_TYPE delay,
                         RETURN_CODE_TYPE result) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  timeout = delay;
  expected_result = result;
  waiting = FALSE;
  ran = FALSE;
  RESET_EVENT(event, &rc);
  check(rc == NO_ERROR, "reset event");
  START(peer, &rc);
  check(rc == NO_ERROR, "start event waiter");
  if (peer == peers[2])
    check(pok_thread_sleep(20000) == POK_ERRNO_OK,
          "let the periodic waiter reach its first release");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the event");
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  EVENT_NAME_TYPE late = "late";
  EVENT_ID_TYPE rejected = -1;
  CREATE_EVENT(late, &rejected, &rc);
  check(rc == INVALID_MODE && rejected == -1, "new event in NORMAL");
  GET_EVENT_ID(late, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1, "rejected event was created");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "clock before overflow check");
  WAIT_EVENT(event, 0x7fffffffffffffffLL, &rc);
  check(rc == INVALID_PARAM, "event wait deadline overflow");
  check_event_status(DOWN, 0);
  start_waiter(peers[0], 4294967296001LL, NO_ERROR);
  check_event_status(DOWN, 1);
  RESET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "reset disturbed a queued waiter");
  check_event_status(DOWN, 1);
  RESUME(peers[0], &rc);
  check(rc == NO_ACTION, "RESUME of unsuspended event waiter");
  GET_PROCESS_STATUS(peers[0], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "RESUME disturbed an unsuspended event wait");
  SUSPEND(peers[0], &rc);
  check(rc == NO_ERROR, "SUSPEND rejected an APEX event waiter");
  RESUME(peers[0], &rc);
  check(rc == NO_ERROR, "RESUME rejected a suspended event waiter");
  GET_PROCESS_STATUS(peers[0], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "RESUME canceled a still-pending event wait");
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && ran, "resumed waiter did not observe event");
  check_event_status(UP, 0);
  WAIT_EVENT(event, 0x7fffffffffffffffLL, &rc);
  check(rc == INVALID_PARAM, "event deadline overflow while event is up");
  WAIT_EVENT(event, 1000000, &rc);
  check(rc == NO_ERROR, "overflow rejection changed the up event");

  start_waiter(peers[1], 100000000, NO_ERROR);
  SUSPEND(peers[1], &rc);
  check(rc == NO_ERROR, "suspend second event waiter");
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "setting event dispatched suspended waiter");
  check_event_status(UP, 0);
  RESET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "reset dispatched a granted waiter");
  check_event_status(DOWN, 0);
  check(pok_thread_sleep(150000) == POK_ERRNO_OK, "wait past event deadline");
  RESUME(peers[1], &rc);
  check(rc == NO_ERROR && ran, "resumed waiter lost its event");

  start_waiter(peers[2], INFINITE_TIME_VALUE, NO_ERROR);
  SUSPEND(peers[2], &rc);
  check(rc == INVALID_MODE, "SUSPEND of a periodic event waiter");
  RESUME(peers[2], &rc);
  check(rc == INVALID_MODE, "RESUME of a periodic event waiter");
  GET_PROCESS_STATUS(peers[2], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "periodic waiter did not stay blocked on the event");
  STOP(peers[2], &rc);
  check(rc == NO_ERROR, "STOP rejected an APEX event waiter");
  GET_PROCESS_STATUS(peers[2], &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped event waiter is not DORMANT");
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "setting event dispatched a stopped waiter");

  start_waiter(peers[0], -2, NO_ERROR);
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && ran, "negative infinite event wait completes on set");

  start_waiter(peers[0], INFINITE_TIME_VALUE, NO_ERROR);
  STOP(peers[0], &rc);
  check(rc == NO_ERROR, "STOP rejected an aperiodic event waiter");
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "aperiodic waiter ran after STOP");

  start_waiter(peers[3], 100000000, TIMED_OUT);
  SUSPEND(peers[3], &rc);
  check(rc == NO_ERROR, "suspend expiring event waiter");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK, "wait past event expiry");
  check_event_status(DOWN, 0);
  SET_EVENT(event, &rc);
  check(rc == NO_ERROR && !ran, "expired waiter ran before RESUME");
  RESUME(peers[3], &rc);
  check(rc == NO_ERROR && ran, "expired waiter did not return after RESUME");

  printf("[apex-process] Event waiter lifecycle verified\n");
  finish();
}

static void check_invalid_event_id(EVENT_ID_TYPE id) {
  RETURN_CODE_TYPE rc;
  EVENT_STATUS_TYPE invalid_status = {.EVENT_STATE = UP,
                                      .WAITING_PROCESSES = 7};
  GET_EVENT_STATUS(id, &invalid_status, &rc);
  check(rc == INVALID_PARAM && invalid_status.EVENT_STATE == UP &&
            invalid_status.WAITING_PROCESSES == 7,
        "invalid event status output");
  SET_EVENT(id, &rc);
  check(rc == INVALID_PARAM, "SET_EVENT of nonexistent event");
  RESET_EVENT(id, &rc);
  check(rc == INVALID_PARAM, "RESET_EVENT of nonexistent event");
  WAIT_EVENT(id, 0, &rc);
  check(rc == INVALID_PARAM, "WAIT_EVENT of nonexistent event");
}

int main(void) {
#ifdef POK_SMALL_EVENT_REFERENCE
  PROCESS_ID_TYPE controller_id;
  RETURN_CODE_TYPE rc;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = controller,
      .BASE_PRIORITY = 5,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .DEADLINE = SOFT,
      .NAME = "controller",
  };
  CREATE_PROCESS(&attr, &controller_id, &rc);
  check(rc == NO_ERROR, "controller create");
  START(controller_id, &rc);
  check(rc == NO_ERROR, "controller start");
#else
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = controller, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK,
        "controller create");
  RETURN_CODE_TYPE rc;
#endif
  EVENT_NAME_TYPE name = "test";
  EVENT_ID_TYPE found = -1;
  GET_EVENT_ID(name, &found, &rc);
  check(rc == INVALID_CONFIG && found == -1, "lookup before event creation");
  check_invalid_event_id(-1);
  check_invalid_event_id(0);
  check_invalid_event_id(0x7fffffff);
  CREATE_EVENT(name, &event, &rc);
  check(rc == NO_ERROR, "create event");
  GET_EVENT_ID(name, &found, &rc);
  check(rc == NO_ERROR && found == event, "lookup after event creation");
  found = -1;
  CREATE_EVENT(name, &found, &rc);
  check(rc == NO_ACTION && found == event, "duplicate event creation");
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = waiter,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "waiter",
  };
  for (unsigned i = 0; i < 4; ++i) {
    process.NAME[0] = 'a' + i;
    process.PERIOD = i == 2 ? 100000000 : INFINITE_TIME_VALUE;
    CREATE_PROCESS(&process, &peers[i], &rc);
    check(rc == NO_ERROR, "create waiter");
  }
#ifdef POK_SMALL_EVENT_REFERENCE
  SET_PARTITION_MODE(NORMAL, &rc);
#else
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
#endif
  return 0;
}
