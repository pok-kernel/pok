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

#include "../../../testsuite/unitary_tests/apex-application-report-check.h"
#include "../../../testsuite/unitary_tests/apex-blackboard-read-check.h"
#include "../../../testsuite/unitary_tests/apex-buffer-would-block-check.h"
#include <arch.h>
#include <arinc653/error.h>
#include <arinc653/event.h>
#include <arinc653/partition.h>
#include <arinc653/semaphore.h>
#include <arinc653/time.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <libc/stdio.h>
#include <middleware/port.h>

static __attribute__((noreturn)) void finish(void) {
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static pok_port_id_t port;
static bool_t faulted;
static bool_t application_raised;

static void fail(const char *reason) {
  printf("[hm] %s\n", reason);
  finish();
}

char *pok_buffers_names[] = {"handler-buffer"};
static BUFFER_ID_TYPE handler_buffer;
char *pok_blackboards_names[] = {"handler-board"};
static BLACKBOARD_ID_TYPE handler_board;

char *pok_arinc653_events_names[] = {"handler-event"};
static EVENT_ID_TYPE handler_event;

char *pok_arinc653_semaphores_names[] = {"handler-sem", "restart-sem",
                                         "queued-sem"};
static SEMAPHORE_ID_TYPE handler_sem;

static SEMAPHORE_ID_TYPE restart_sem;
static uint32_t restart_waiter;
static volatile bool_t restart_waiter_entered;

static SEMAPHORE_ID_TYPE queued_sem;
static uint32_t queued_waiter;
static volatile bool_t queued_waiter_entered;

static void wait_ungranted_across_restart(void) {
  RETURN_CODE_TYPE rc;
  queued_waiter_entered = TRUE;
  WAIT_SEMAPHORE(queued_sem, INFINITE_TIME_VALUE, &rc);
  fail("ungranted semaphore waiter returned unexpectedly");
}

static void check_recreated_semaphore(SEMAPHORE_ID_TYPE id) {
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    fail("restart semaphore retained a grant");
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ERROR)
    fail("signal recreated semaphore");
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    fail("fresh signal lost to an old waiter");
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    fail("fresh signal delivered more than once");
}

static void wait_across_restart(void) {
  RETURN_CODE_TYPE rc;
  restart_waiter_entered = TRUE;
  WAIT_SEMAPHORE(restart_sem, INFINITE_TIME_VALUE, &rc);
  fail("pre-restart semaphore waiter returned unexpectedly");
}

static bool_t semaphore_rejects_handler_wait(void) {
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(handler_sem, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  WAIT_SEMAPHORE(handler_sem, 1000000, &rc);
  if (rc != INVALID_MODE)
    return FALSE;
  SIGNAL_SEMAPHORE(handler_sem, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_SEMAPHORE(handler_sem, 1000000, &rc);
  return rc == NO_ERROR;
}

static bool_t event_rejects_handler_wait(void) {
  RETURN_CODE_TYPE rc;
  WAIT_EVENT(handler_event, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  WAIT_EVENT(handler_event, 1000000, &rc);
  if (rc != INVALID_MODE)
    return FALSE;
  SET_EVENT(handler_event, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_EVENT(handler_event, 1000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  RESET_EVENT(handler_event, &rc);
  return rc == NO_ERROR;
}

static void handle_error(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;

  TIMED_WAIT(1000000, &rc);
  if (rc != INVALID_MODE)
    fail("error handler timed wait was not rejected");
  TIMED_WAIT(0, &rc);
  if (rc != INVALID_MODE)
    fail("error handler zero wait was not rejected");
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_MODE)
    fail("error handler periodic wait was not rejected");
  GET_ERROR_STATUS(&status, &rc);
  if (rc != NO_ERROR)
    fail("handler dispatched without an error");
  RETURN_CODE_TYPE drained_rc;
  GET_ERROR_STATUS(&status, &drained_rc);
  if (drained_rc != NO_ACTION)
    fail("reported error was not consumed");

  if (!application_raised &&
      !apex_blackboard_check_ineligible_reader(handler_board))
    fail("blackboard read caller eligibility");

  if (application_raised) {
    if (!semaphore_rejects_handler_wait())
      fail("semaphore wait caller eligibility");
    if (!event_rejects_handler_wait())
      fail("event wait caller eligibility");
    if (!check_buffer_would_block(handler_buffer))
      fail("buffer wait caller eligibility");
    if (rc != NO_ERROR || status.ERROR_CODE != APPLICATION_ERROR ||
        status.FAILED_PROCESS_ID != 1 || status.LENGTH != 3 ||
        status.MESSAGE[0] != 'P' || status.MESSAGE[1] != 'O' ||
        status.MESSAGE[2] != 'K' || status.FAILED_ADDRESS != 0)
      fail("unexpected application error status");
    printf("[hm] application error attributed to receiver\n");
    finish();
  }

#if (defined(__powerpc__) && !defined(POK_PREP_NUMERIC_RECOVERY)) ||           \
    (defined(__sparc__) && !defined(POK_LEON3_NUMERIC_RECOVERY))
  if (rc != NO_ERROR || status.ERROR_CODE != APPLICATION_ERROR ||
      status.FAILED_PROCESS_ID != 1 || status.LENGTH != 1 ||
      status.MESSAGE[0] != 'R' || !faulted)
    fail("unexpected restart request");
#ifdef POK_APEX_COLD_RESTART_PROBE
  printf("[hm] application error in receiver; requesting cold restart\n");
#else
  printf("[hm] application error in receiver; requesting warm restart\n");
#endif
#else
  // The receiver worker is the first thread after the partition's main thread.
  if (rc != NO_ERROR || status.ERROR_CODE != NUMERIC_ERROR ||
      status.FAILED_PROCESS_ID != 1 || status.LENGTH != 0 || !faulted)
    fail("unexpected error status");

#ifdef POK_APEX_COLD_RESTART_PROBE
  printf("[hm] numeric error in receiver; requesting cold restart\n");
#else
  printf("[hm] numeric error in receiver; requesting warm restart\n");
#endif
#endif
  SET_EVENT(handler_event, &rc);
  if (rc != NO_ERROR)
    fail("set event before restart");
  SIGNAL_SEMAPHORE(handler_sem, &rc);
  if (rc != NO_ERROR)
    fail("seed semaphore before restart");
  pok_thread_attr_t waiter_status;
  if (!restart_waiter_entered ||
      pok_thread_status(restart_waiter, &waiter_status) != POK_ERRNO_OK ||
      waiter_status.state == 0 || waiter_status.state == 1 ||
      pok_syscall2(POK_SYSCALL_THREAD_SUSPEND_TARGET, restart_waiter, 1) !=
          POK_ERRNO_OK)
    fail("restart waiter did not block and suspend");
  SIGNAL_SEMAPHORE(restart_sem, &rc);
  if (rc != NO_ERROR)
    fail("reserve semaphore grant before restart");
  WAIT_SEMAPHORE(restart_sem, 0, &rc);
  if (rc != NOT_AVAILABLE)
    fail("reserved semaphore grant was available to poll");
  if (!queued_waiter_entered ||
      pok_thread_status(queued_waiter, &waiter_status) != POK_ERRNO_OK ||
      waiter_status.state == 0 || waiter_status.state == 1)
    fail("ungranted restart waiter was not blocked");
#ifdef POK_APEX_COLD_RESTART_PROBE
  SET_PARTITION_MODE(COLD_START, &rc);
#else
  SET_PARTITION_MODE(WARM_START, &rc);
#endif
  fail("explicit restart returned");
}

static void receive_values(void) {
  if (restart_waiter != 0) {
    if (pok_thread_sleep(15000) != POK_ERRNO_OK || !restart_waiter_entered ||
        !queued_waiter_entered)
      fail("restart waiter did not start");
  }
  for (;;) {
    int value;
    pok_port_size_t length;
    pok_ret_t rc =
        pok_port_queueing_receive(port, 0, sizeof(value), &value, &length);
    if (rc == POK_ERRNO_EMPTY)
      continue;
    if (rc != POK_ERRNO_OK || length != sizeof(value))
      fail("receive failed");

    if (value == 2 && !faulted) {
      if (!apex_application_report_checks())
        fail("application report failed");
      faulted = TRUE;
#if (defined(__powerpc__) && !defined(POK_PREP_NUMERIC_RECOVERY)) ||           \
    (defined(__sparc__) && !defined(POK_LEON3_NUMERIC_RECOVERY))
      APEX_BYTE warm_request[] = {'R'};
      RETURN_CODE_TYPE restart_rc;
      printf("[hm] receiver got 2; raising application error\n");
      RAISE_APPLICATION_ERROR(APPLICATION_ERROR, warm_request,
                              sizeof(warm_request), &restart_rc);
      if (restart_rc != NO_ERROR)
        fail("restart request failed");
      pok_thread_stop_self();
      fail("restart request was not handled");
#else
      printf("[hm] receiver got 2; raising divide error\n");
#ifdef __sparc__
      unsigned quotient;
      asm volatile("udiv %1, %%g0, %0" : "=r"(quotient) : "r"(1U));
#else
      pok_division_by_zero_error();
#endif
      fail("divide error returned");
#endif
    }
    if (value != 3 || faulted)
      fail("expected value 3 in a reinitialized receiver");

    PARTITION_STATUS_TYPE partition;
    RETURN_CODE_TYPE status_rc;
    GET_PARTITION_STATUS(&partition, &status_rc);
    if (status_rc != NO_ERROR || partition.OPERATING_MODE != NORMAL ||
        partition.START_CONDITION != PARTITION_RESTART)
      fail("reinitialized receiver reported the wrong start condition");

    printf("[hm] reinitialized receiver got 3\n");
    application_raised = TRUE;
    APEX_BYTE message[] = {'P', 'O', 'K'};
    RETURN_CODE_TYPE raise_rc;
    RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message),
                            &raise_rc);
    if (raise_rc != NO_ERROR)
      fail("application raise failed");
    pok_thread_stop_self();
    fail("application error was not handled");
  }
}

int main(void) {
  RETURN_CODE_TYPE rc;
  char name[] = "datain";
  uint32_t worker;
  pok_thread_attr_t attr = {.priority = 10, .entry = receive_values};

  printf("[hm] receiver initialization\n");
  ERROR_STATUS_TYPE status;
  GET_ERROR_STATUS(&status, &rc);
  if (rc != INVALID_CONFIG)
    fail("error status is only available to the handler");

  if (faulted ||
      pok_port_queueing_create(name, 128, POK_PORT_DIRECTION_IN,
                               POK_QUEUEING_DISCIPLINE_FIFO,
                               &port) != POK_ERRNO_OK ||
      pok_thread_create(&worker, &attr) != POK_ERRNO_OK)
    fail("receiver setup failed");

  EVENT_NAME_TYPE event_name = "handler-event";
  CREATE_EVENT(event_name, &handler_event, &rc);
  if (rc != NO_ERROR)
    fail("handler event setup failed");
  SEMAPHORE_NAME_TYPE sem_name = "handler-sem";
  CREATE_SEMAPHORE(sem_name, 0, 1, FIFO, &handler_sem, &rc);
  if (rc != NO_ERROR)
    fail("handler semaphore setup failed");
  WAIT_SEMAPHORE(handler_sem, 0, &rc);
  if (rc != NOT_AVAILABLE)
    fail("handler semaphore retained a token");
  BUFFER_NAME_TYPE buffer_name = "handler-buffer";
  CREATE_BUFFER(buffer_name, 1, 1, FIFO, &handler_buffer, &rc);
  if (rc != NO_ERROR)
    fail("handler buffer setup failed");
  BLACKBOARD_NAME_TYPE board_name = "handler-board";
  CREATE_BLACKBOARD(board_name, 1, &handler_board, &rc);
  if (rc != NO_ERROR)
    fail("handler blackboard setup failed");
  CREATE_ERROR_HANDLER(handle_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ERROR)
    fail("error handler setup failed");
  CREATE_ERROR_HANDLER(handle_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ACTION)
    fail("duplicate handler registration");

  PARTITION_STATUS_TYPE boot;
  GET_PARTITION_STATUS(&boot, &rc);
  if (rc != NO_ERROR)
    fail("partition status before restart semaphore setup");
  SEMAPHORE_NAME_TYPE restart_name = "restart-sem";
  CREATE_SEMAPHORE(restart_name, 0, 1, FIFO, &restart_sem, &rc);
  if (rc != NO_ERROR)
    fail("restart semaphore setup");
  SEMAPHORE_NAME_TYPE queued_name = "queued-sem";
  CREATE_SEMAPHORE(queued_name, 0, 1, FIFO, &queued_sem, &rc);
  if (rc != NO_ERROR)
    fail("queued semaphore setup");
#ifdef POK_APEX_COLD_RESTART_PROBE
  if (boot.START_CONDITION == PARTITION_RESTART &&
      boot.OPERATING_MODE != COLD_START)
    fail("explicit cold restart did not enter COLD_START");
#endif
  if (boot.START_CONDITION == PARTITION_RESTART) {
    check_recreated_semaphore(restart_sem);
    check_recreated_semaphore(queued_sem);
  } else {
    pok_thread_attr_t waiter = {.priority = 11, .entry = wait_across_restart};
    if (pok_thread_create(&restart_waiter, &waiter) != POK_ERRNO_OK)
      fail("restart waiter setup");
    waiter.entry = wait_ungranted_across_restart;
    if (pok_thread_create(&queued_waiter, &waiter) != POK_ERRNO_OK)
      fail("ungranted restart waiter setup");
  }

  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
