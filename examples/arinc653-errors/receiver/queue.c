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

#ifdef POK_QUEUE_HANDLER_SEND_TEST
#include "../../../testsuite/unitary_tests/apex-queue-handler-send-check.h"
#elif defined(POK_QUEUE_HANDLER_RECEIVE_TEST)
#include "../../../testsuite/unitary_tests/apex-queue-handler-receive-check.h"
#endif
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/queueing.h>
#ifdef POK_QUEUE_RESTART_GRANT
#include <arinc653/process.h>
#endif
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static QUEUING_PORT_ID_TYPE port;
#if !defined(POK_QUEUE_HANDLER_SEND_TEST) &&                                   \
    !defined(POK_QUEUE_HANDLER_RECEIVE_TEST)
static bool_t restarted;
#endif
#ifdef POK_QUEUE_RESTART_GRANT
static PROCESS_ID_TYPE receiver;
#endif

static __attribute__((noreturn)) void finish(void) {
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check(bool_t passed, const char *why) {
  if (!passed) {
    printf("[hm] queue restart failed: %s\n", why);
    finish();
  }
}

#if defined(POK_QUEUE_HANDLER_SEND_TEST) ||                                    \
    defined(POK_QUEUE_HANDLER_RECEIVE_TEST)
static void handler(void) {
  ERROR_STATUS_TYPE error;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&error, &rc);
  check(rc == NO_ERROR && error.ERROR_CODE == APPLICATION_ERROR,
        "queue error handler attribution");

#ifdef POK_QUEUE_HANDLER_RECEIVE_TEST
  check(apex_queue_handler_receive_check(port),
        "check immediate receive and empty-queue eligibility");
  printf("[hm] framed queue receives from error handler verified\n");
#else
  const char *failure = apex_queue_handler_send_check(port);
  check(failure == 0, failure);

  printf("[hm] framed queue sends from error handler verified\n");
#endif
  finish();
}

static void trigger_handler(void) {
  APEX_BYTE reason = 'S';
  RETURN_CODE_TYPE rc;
#ifdef POK_QUEUE_HANDLER_RECEIVE_TEST
  QUEUING_PORT_STATUS_TYPE queue;
  do {
    GET_QUEUING_PORT_STATUS(port, &queue, &rc);
    check(rc == NO_ERROR, "inspect queue before triggering handler");
  } while (queue.NB_MESSAGE == 0);
  check(queue.NB_MESSAGE == 1 && queue.WAITING_PROCESSES == 0,
        "exactly one unreserved frame before triggering handler");
#endif
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, &reason, 1, &rc);
  check(rc == NO_ERROR, "trigger queue error handler");
  pok_thread_stop_self();
  check(FALSE, "queue error probe returned");
}

int main(void) {
  RETURN_CODE_TYPE rc;
#ifdef POK_QUEUE_HANDLER_RECEIVE_TEST
  QUEUING_PORT_NAME_TYPE name = "datain";
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &port, &rc);
  check(rc == NO_ERROR, "open handler destination");
#else
  QUEUING_PORT_NAME_TYPE name = "dataout";
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &port, &rc);
  check(rc == NO_ERROR, "open handler source");
#endif
  uint32_t worker;
  pok_thread_attr_t attr = {.priority = 10, .entry = trigger_handler};
  check(pok_thread_create(&worker, &attr) == POK_ERRNO_OK,
        "create queue error probe");
  CREATE_ERROR_HANDLER(handler, POK_DEFAULT_STACK_SIZE, &rc);
  check(rc == NO_ERROR, "create queue error handler");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
#else
static void handler(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  check(rc == NO_ERROR && status.ERROR_CODE == APPLICATION_ERROR,
        "error handler attribution");
  QUEUING_PORT_STATUS_TYPE before, after;
  GET_QUEUING_PORT_STATUS(port, &before, &rc);
  check(rc == NO_ERROR, "inspect queue before handler receives");
  APEX_BYTE data[4] = {23, 24, 42, 43};
  MESSAGE_SIZE_TYPE len = -1;
  RECEIVE_QUEUING_MESSAGE(port, 0, data, &len, &rc);
  check(rc == NOT_AVAILABLE && len == 0,
        "error handler can poll when no frame is available");
  len = -1;
  RECEIVE_QUEUING_MESSAGE(port, 10000000, data, &len, &rc);
  check(rc == INVALID_MODE && len == 0,
        "error handler cannot block on framed receive");
  check(data[0] == 23 && data[1] == 24 && data[2] == 42 && data[3] == 43,
        "rejected handler receives did not copy data");
  GET_QUEUING_PORT_STATUS(port, &after, &rc);
  check(rc == NO_ERROR && after.NB_MESSAGE == before.NB_MESSAGE &&
            after.WAITING_PROCESSES == before.WAITING_PROCESSES,
        "handler receives left queue and waiters unchanged");
  SET_PARTITION_MODE(WARM_START, &rc);
  check(FALSE, "restart returned");
}

static void waiter(void) {
  APEX_BYTE data[4];
  MESSAGE_SIZE_TYPE len = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_QUEUING_MESSAGE(port, restarted ? 10000000 : INFINITE_TIME_VALUE,
                          data, &len, &rc);
  check(restarted && rc == TIMED_OUT && len == 0, "fresh receive timeout");
#ifdef POK_QUEUE_RESTART_GRANT
  printf("[hm] framed queue restart discarded the abandoned grant\n");
#else
  printf("[hm] framed queue restart released the blocked waiter\n");
#endif
  finish();
}

static void observer(void) {
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  do {
    GET_QUEUING_PORT_STATUS(port, &status, &rc);
    check(rc == NO_ERROR, "inspect waiters");
  } while (status.WAITING_PROCESSES == 0);
  check(status.WAITING_PROCESSES == 1 && status.NB_MESSAGE == 0,
        "one blocked receiver before restart");
#ifdef POK_QUEUE_RESTART_GRANT
  SUSPEND(receiver, &rc);
  check(rc == NO_ERROR, "suspend queued receiver before grant");
  do {
    GET_QUEUING_PORT_STATUS(port, &status, &rc);
    check(rc == NO_ERROR, "inspect grant");
  } while (status.NB_MESSAGE == 0);
  check(status.WAITING_PROCESSES == 0 && status.NB_MESSAGE == 1,
        "sender assigned a frame to the suspended receiver");
  APEX_BYTE data[4];
  MESSAGE_SIZE_TYPE len = -1;
  RECEIVE_QUEUING_MESSAGE(port, 0, data, &len, &rc);
  check(rc == NOT_AVAILABLE && len == 0, "frame reserved before restart");
  CLEAR_QUEUING_PORT(port, &rc);
  check(rc == NO_ERROR, "clear while frame is reserved");
#endif
  APEX_BYTE reason = 'R';
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, &reason, 1, &rc);
  check(rc == NO_ERROR, "request restart");
  pok_thread_stop_self();
  check(FALSE, "observer returned");
}

int main(void) {
#ifdef POK_QUEUE_INIT_SEND_TEST
  /* The sender alone verifies the source queue while still in INIT. */
  for (;;)
    ;
#endif
  RETURN_CODE_TYPE rc;
  PARTITION_STATUS_TYPE partition;
  GET_PARTITION_STATUS(&partition, &rc);
  check(rc == NO_ERROR, "partition status");
  restarted = partition.START_CONDITION == PARTITION_RESTART;
  check(restarted ? partition.OPERATING_MODE == WARM_START
                  : partition.START_CONDITION == NORMAL_START,
        "partition start condition");

  QUEUING_PORT_NAME_TYPE name = "datain";
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &port, &rc);
  check(rc == (restarted ? NO_ACTION : NO_ERROR), "open framed destination");
  if (restarted) {
    QUEUING_PORT_STATUS_TYPE status;
    GET_QUEUING_PORT_STATUS(port, &status, &rc);
    check(rc == NO_ERROR && status.NB_MESSAGE == 0 &&
              status.WAITING_PROCESSES == 0,
          "no original waiters after restart");
    APEX_BYTE data[4] = {23, 24, 42, 43};
    MESSAGE_SIZE_TYPE len = -1;
    RECEIVE_QUEUING_MESSAGE(port, 10000000, data, &len, &rc);
    check(rc == INVALID_MODE && len == 0 && data[0] == 23,
          "initialization rejects a timed receive that would block");
  }
  uint32_t worker;
  pok_thread_attr_t attr = {.priority = 20, .entry = waiter};
#ifdef POK_QUEUE_RESTART_GRANT
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = waiter,
      .BASE_PRIORITY = 20,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "receiver",
  };
  CREATE_PROCESS(&process, &receiver, &rc);
  check(rc == NO_ERROR && receiver == 1, "reuse receiver process ID");
  START(receiver, &rc);
  check(rc == NO_ERROR, "start receiver");
#else
  check(pok_thread_create(&worker, &attr) == POK_ERRNO_OK && worker == 3,
        "reuse receiver process ID");
#endif
  if (!restarted) {
    attr.priority = 10;
    attr.entry = observer;
    check(pok_thread_create(&worker, &attr) == POK_ERRNO_OK, "create observer");
    CREATE_ERROR_HANDLER(handler, POK_DEFAULT_STACK_SIZE, &rc);
    check(rc == NO_ERROR, "create restart handler");
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
#endif
