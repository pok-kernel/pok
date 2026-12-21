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
#include <arch.h>
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/time.h>
#include <core/partition.h>
#include <core/shutdown.h>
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
  if (rc == NO_ACTION)
    fail("handler dispatched without an error");

  if (application_raised) {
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
  printf("[hm] application error in receiver; requesting warm restart\n");
#else
  // The receiver worker is the first thread after the partition's main thread.
  if (rc != NO_ERROR || status.ERROR_CODE != NUMERIC_ERROR ||
      status.FAILED_PROCESS_ID != 1 || status.LENGTH != 0 || !faulted)
    fail("unexpected error status");

  printf("[hm] numeric error in receiver; requesting warm restart\n");
#endif
  SET_PARTITION_MODE(WARM_START, &rc);
  fail("warm restart returned");
}

static void receive_values(void) {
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

  CREATE_ERROR_HANDLER(handle_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ERROR)
    fail("error handler setup failed");
  CREATE_ERROR_HANDLER(handle_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ACTION)
    fail("duplicate handler registration");

  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
