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

#include <arinc653/buffer.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_buffers_names[] = {"test"};
static BUFFER_ID_TYPE buffer;
static PROCESS_ID_TYPE first, second;
static volatile bool_t holding;
static volatile bool_t first_done, second_done;
static bool_t receive_probe, polling_probe, count_only_probe, staged_probe;
static bool_t mutation_probe;

static void finish(const char *result) {
  printf("[buffer] %s\n", result);
  pok_shutdown();
  for (;;)
    ;
}

static void check(bool_t result, const char *why) {
  if (!result)
    finish(why);
}

static void wait_ns(SYSTEM_TIME_TYPE delay) {
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(delay, &rc);
  check(rc == NO_ERROR, "copy waiter fixture sleep failed");
}

static void pause_transfer(void) {
  if (!holding) {
    holding = TRUE;
    wait_ns(40000000);
  }
}

void pok_buffer_test_before_copy(void) {
  if (!staged_probe && !mutation_probe)
    pause_transfer();
}

void pok_buffer_test_before_staging(void) {
  if (mutation_probe)
    pause_transfer();
}

void pok_buffer_test_before_publish(void) {
  if (staged_probe)
    pause_transfer();
}

void pok_buffer_test_before_copy_lock(void) {
  if (count_only_probe)
    pok_buffer_test_before_copy();
}

static void send(APEX_BYTE value) {
  RETURN_CODE_TYPE rc;
  SEND_BUFFER(buffer, &value, 1, polling_probe ? 0 : 100000000, &rc);
  check(rc == NO_ERROR, "copy waiter fixture send failed");
}

static void holder(void) {
  send(41);
  first_done = TRUE;
  STOP_SELF();
}

static void contender(void) {
  if (receive_probe) {
    APEX_BYTE value;
    MESSAGE_SIZE_TYPE length;
    RETURN_CODE_TYPE rc;
    RECEIVE_BUFFER(buffer, polling_probe ? 0 : 100000000, &value, &length, &rc);
    finish("stopped receiver returned");
  }
  send(42);
  second_done = TRUE;
  STOP_SELF();
}

static void waiters(MESSAGE_RANGE_TYPE expected) {
  BUFFER_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_BUFFER_STATUS(buffer, &status, &rc);
  check(rc == NO_ERROR && status.WAITING_PROCESSES == expected,
        "copy lock waiter count differed");
}

static void check_contention(bool_t stop_waiter) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  wait_ns(1000000);
  check(holding && !first_done, "first sender did not hold copy lock");
  waiters(0);
  START(second, &rc);
  check(rc == NO_ERROR, "failed to start copy lock contender");
  wait_ns(1000000);
  GET_PROCESS_STATUS(second, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING && !second_done,
        "second sender did not wait on copy lock");
  waiters(1);
  if (stop_waiter) {
    STOP(second, &rc);
    check(rc == NO_ERROR, "STOP rejected copy lock contender");
    GET_PROCESS_STATUS(second, &status, &rc);
    check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
          "stopped copy lock contender not dormant");
    waiters(0);
  }
  wait_ns(50000000);
  check(first_done && second_done != stop_waiter,
        "copy lock holder or contender completed incorrectly");
  waiters(0);
  if (stop_waiter) {
    APEX_BYTE replacement = 77;
    SEND_BUFFER(buffer, &replacement, 1, 0, &rc);
    check(rc == NO_ERROR,
          "STOP while waiting for copy lock leaked sender slot");
  }
  const APEX_BYTE expected_values[] = {41, stop_waiter ? 77 : 42};
  for (unsigned i = 0; i < 2; ++i) {
    APEX_BYTE value = 0;
    MESSAGE_SIZE_TYPE length;
    RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
    check(rc == NO_ERROR && length == 1 && value == expected_values[i],
          "copy lock contention lost or reordered a message");
  }
  APEX_BYTE value;
  MESSAGE_SIZE_TYPE length;
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "copy lock contention duplicated a message");
}

static void stop_at_boundary(PROCESS_ID_TYPE worker) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  holding = FALSE;
  START(worker, &rc);
  check(rc == NO_ERROR, "start buffer STOP probe worker");
  wait_ns(1000000);
  GET_PROCESS_STATUS(worker, &status, &rc);
  check(rc == NO_ERROR && holding && status.PROCESS_STATE == WAITING,
        "worker did not reach STOP probe boundary");
  STOP(worker, &rc);
  check(rc == NO_ERROR, "STOP rejected buffer probe worker");
  GET_PROCESS_STATUS(worker, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "buffer probe worker did not stop");
}

static void check_pre_copy_stop(bool_t poll) {
  receive_probe = FALSE;
  polling_probe = poll;
  stop_at_boundary(first);
  APEX_BYTE value = 99;
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0 && value == 99,
        "pre-copy STOP exposed a sender message");
  send(71);
  send(72);
  receive_probe = TRUE;
  stop_at_boundary(second);
  for (APEX_BYTE expected = 71; expected <= 72; ++expected) {
    RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
    check(rc == NO_ERROR && length == 1 && value == expected,
          "pre-copy receiver STOP lost or reordered data");
  }
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "pre-copy receiver STOP duplicated data");
}

static void check_staged_stop(void) {
  count_only_probe = FALSE;
  polling_probe = FALSE;
  staged_probe = TRUE;
  receive_probe = FALSE;
  stop_at_boundary(first);

  APEX_BYTE value = 0;
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NO_ERROR && length == 1 && value == 41,
        "staged sender STOP did not publish its message");
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "staged sender STOP duplicated the message");

  send(71);
  send(72);
  receive_probe = TRUE;
  stop_at_boundary(second);
  value = 73;
  SEND_BUFFER(buffer, &value, 1, 0, &rc);
  check(rc == NO_ERROR, "staged receiver STOP did not publish a slot");
  SEND_BUFFER(buffer, &value, 1, 0, &rc);
  check(rc == NOT_AVAILABLE, "staged receiver STOP published a duplicate slot");

  for (APEX_BYTE expected = 72; expected <= 73; ++expected) {
    RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
    check(rc == NO_ERROR && length == 1 && value == expected,
          "staged receiver STOP changed surviving FIFO data");
  }
  RECEIVE_BUFFER(buffer, 0, &value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "staged receiver STOP left an extra message");
}

static void observer(void) {
  check_contention(FALSE);
  holding = FALSE;
  first_done = FALSE;
  second_done = FALSE;
  RETURN_CODE_TYPE rc;
  START(first, &rc);
  check(rc == NO_ERROR, "restart copy lock holder for STOP check");
  check_contention(TRUE);
  check_pre_copy_stop(FALSE);
  check_pre_copy_stop(TRUE);
  count_only_probe = TRUE;
  check_pre_copy_stop(FALSE);
  check_pre_copy_stop(TRUE);
  check_staged_stop();
  staged_probe = FALSE;
  mutation_probe = TRUE;
  check_pre_copy_stop(FALSE);
  check_pre_copy_stop(TRUE);
  finish("copy lock waiter count verified");
}

int main(void) {
  RETURN_CODE_TYPE rc;
  BUFFER_NAME_TYPE name = "test";
  CREATE_BUFFER(name, 1, 2, FIFO, &buffer, &rc);
  check(rc == NO_ERROR, "create copy waiter buffer");
  PROCESS_ATTRIBUTE_TYPE attr = {.ENTRY_POINT = holder,
                                 .STACK_SIZE = 2048,
                                 .BASE_PRIORITY = 10,
                                 .PERIOD = INFINITE_TIME_VALUE,
                                 .TIME_CAPACITY = INFINITE_TIME_VALUE,
                                 .DEADLINE = SOFT,
                                 .NAME = "holder"};
  CREATE_PROCESS(&attr, &first, &rc);
  check(rc == NO_ERROR, "create copy lock holder");
  attr.NAME[0] = 'c';
  attr.ENTRY_POINT = contender;
  CREATE_PROCESS(&attr, &second, &rc);
  check(rc == NO_ERROR, "create copy lock contender");
  attr.NAME[0] = 'o';
  attr.ENTRY_POINT = observer;
  attr.BASE_PRIORITY = 9;
  PROCESS_ID_TYPE watch;
  CREATE_PROCESS(&attr, &watch, &rc);
  check(rc == NO_ERROR, "create copy lock observer");
  START(first, &rc);
  check(rc == NO_ERROR, "start copy lock holder");
  START(watch, &rc);
  check(rc == NO_ERROR, "start copy lock observer");
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
