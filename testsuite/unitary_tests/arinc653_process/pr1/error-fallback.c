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

#ifdef POK_APEX_ERROR_FAULTED_PROBE
#include <arch.h>
#endif
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

#if defined(POK_APEX_ERROR_FAULTED_PROBE) &&                                   \
    !defined(POK_APEX_ERROR_FAULTED_APERIODIC_PROBE)
#define REPORTER_PERIOD 200000000
#else
#define REPORTER_PERIOD INFINITE_TIME_VALUE
#endif

static PROCESS_ID_TYPE reporter;
static volatile unsigned int handler_completions;
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
#ifdef POK_APEX_ERROR_BACKLOG_COLD_RESTART_PROBE
#define BACKLOG_RESTART_MODE COLD_START
#define BACKLOG_RESTART_LABEL "cold"
#define BACKLOG_RESTART_TITLE "Cold"
#else
#define BACKLOG_RESTART_MODE WARM_START
#define BACKLOG_RESTART_LABEL "warm"
#define BACKLOG_RESTART_TITLE "Warm"
#endif
static bool_t restarted;
#endif
#ifdef POK_APEX_ERROR_FAULT_RETRY_PROBE
static volatile unsigned int reporter_entries;
#endif

static void finish(void) {
#if !defined(__sparc__) && !defined(__powerpc__)
  pok_shutdown();
#endif
  for (;;)
    ;
}

static void fail(const char *step, RETURN_CODE_TYPE rc) {
  printf("[apex-error-fallback] %s failed: %d\n", step, rc);
  finish();
}

static void raise_error(APEX_BYTE value) {
  RETURN_CODE_TYPE rc;
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, &value, 1, &rc);
  if (rc != NO_ERROR)
    fail("raise", rc);
}

static void check_no_process_id(const char *step) {
  PROCESS_ID_TYPE id = -7;
  RETURN_CODE_TYPE rc;
  GET_MY_ID(&id, &rc);
  if (rc != INVALID_MODE || id != -7)
    fail(step, rc);
}

static void check_error_status_rejected(void) {
  ERROR_STATUS_TYPE status = {
      .FAILED_ADDRESS = (SYSTEM_ADDRESS_TYPE)1,
      .FAILED_PROCESS_ID = -7,
      .ERROR_CODE = POWER_FAIL,
      .LENGTH = 1,
      .MESSAGE = {'Q'},
  };
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  if (rc != INVALID_CONFIG || status.FAILED_ADDRESS != (SYSTEM_ADDRESS_TYPE)1 ||
      status.FAILED_PROCESS_ID != -7 || status.ERROR_CODE != POWER_FAIL ||
      status.LENGTH != 1 || status.MESSAGE[0] != 'Q')
    fail("GET_ERROR_STATUS outside handler", rc);
}

static void handle_error(void) {
  check_no_process_id("error handler GET_MY_ID");
#ifdef POK_APEX_ERROR_FAULTED_PROBE
  ERROR_STATUS_TYPE error;
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&error, &rc);
  if (rc != NO_ERROR || error.ERROR_CODE != NUMERIC_ERROR ||
      error.FAILED_PROCESS_ID != reporter)
    fail("read numeric error", rc);
  GET_PROCESS_STATUS(reporter, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != FAULTED)
    fail("numeric worker state", rc);
#ifdef POK_APEX_ERROR_FAULT_RETRY_PROBE
  if (handler_completions != 0) {
    if (handler_completions != 1 || reporter_entries != 1)
      fail("numeric worker did not retry its saved context", rc);
    STOP(reporter, &rc);
    if (rc != NO_ERROR)
      fail("stop retried worker", rc);
    printf("[apex-error-fallback] Numeric worker retried the faulting "
           "instruction\n");
    finish();
  }
#endif
  START(reporter, &rc);
  if (rc != NO_ACTION)
    fail("start faulted worker", rc);
  SUSPEND(reporter, &rc);
  if (rc != INVALID_MODE)
    fail("suspend faulted worker", rc);
  RESUME(reporter, &rc);
  if (rc != NO_ERROR)
    fail("resume faulted worker", rc);
  GET_PROCESS_STATUS(reporter, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != READY ||
      status.ATTRIBUTES.PERIOD != REPORTER_PERIOD)
    fail("resumed worker state", rc);
#ifndef POK_APEX_ERROR_FAULT_RETRY_PROBE
  STOP(reporter, &rc);
  if (rc != NO_ERROR)
    fail("stop resumed worker", rc);
  GET_PROCESS_STATUS(reporter, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != DORMANT)
    fail("stopped numeric worker state", rc);
  START(reporter, &rc);
  if (rc != NO_ERROR)
    fail("restart numeric worker", rc);
#endif
#elif defined(POK_APEX_ERROR_BACKLOG_PROBE)
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  if (rc != NO_ERROR)
    fail("read pending error", rc);
  switch (handler_completions) {
  case 0: {
    if (status.ERROR_CODE != APPLICATION_ERROR ||
        status.FAILED_PROCESS_ID != reporter ||
        status.LENGTH != MAX_ERROR_MESSAGE_SIZE)
      fail("first pending error", rc);
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
    if (restarted) {
      GET_ERROR_STATUS(&status, &rc);
      if (rc != NO_ACTION)
        fail("old pending error survived restart", rc);
      break;
    }
#endif
    APEX_BYTE nested[] = {'H', 0, '!'};
    RAISE_APPLICATION_ERROR(APPLICATION_ERROR, nested, sizeof(nested), &rc);
    if (rc != NO_ERROR)
      fail("seed backlog", rc);
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
    fail("old handler resumed after restart request", rc);
#endif
    break;
  }
  case 1:
    if (status.ERROR_CODE != NUMERIC_ERROR || status.LENGTH != 0)
      fail("second pending error", rc);
    break;
  case 2:
    if (status.ERROR_CODE != ILLEGAL_REQUEST || status.LENGTH != 0)
      fail("third pending error", rc);
#ifdef POK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE
    break;
  case 3:
    if (status.ERROR_CODE != STACK_OVERFLOW || status.LENGTH != 0)
      fail("fourth pending error", rc);
    break;
  case 4:
    if (status.ERROR_CODE != MEMORY_VIOLATION || status.LENGTH != 0)
      fail("fifth pending error", rc);
#endif
    GET_ERROR_STATUS(&status, &rc);
    if (rc != NO_ACTION)
      fail("drain backlog", rc);
    break;
  default:
    fail("unexpected handler redispatch", rc);
  }
#elif !defined(POK_APEX_ERROR_UNREAD_PROBE)
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  if (rc != NO_ERROR || status.ERROR_CODE != APPLICATION_ERROR ||
      status.FAILED_PROCESS_ID != reporter ||
      status.LENGTH != MAX_ERROR_MESSAGE_SIZE || status.MESSAGE[0] != 'P' ||
      status.MESSAGE[MAX_ERROR_MESSAGE_SIZE - 1] != 'Z')
    fail("read process error", rc);
  if (handler_completions == 0) {
    APEX_BYTE nested[] = {'H', 0, '!'};
    RAISE_APPLICATION_ERROR(APPLICATION_ERROR, nested, sizeof(nested), &rc);
    if (rc != NO_ERROR)
      fail("raise from handler", rc);
  }
  GET_ERROR_STATUS(&status, &rc);
  if (rc != NO_ACTION)
    fail("drain process error", rc);
#endif
  ++handler_completions;
  STOP_SELF();
  fail("handler STOP_SELF returned", NO_ERROR);
}

static void report_error(void) {
  PARTITION_STATUS_TYPE partition;
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&partition, &rc);
  if (rc != NO_ERROR || partition.OPERATING_MODE != NORMAL)
    fail("reporter mode", rc);
  PROCESS_ID_TYPE id = -7;
  GET_MY_ID(&id, &rc);
  if (rc != NO_ERROR || id != reporter)
    fail("reporter GET_MY_ID", rc);
  check_error_status_rejected();
  CREATE_ERROR_HANDLER(report_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ACTION)
    fail("duplicate handler in NORMAL", rc);
#ifdef POK_APEX_ERROR_FAULTED_PROBE
#ifdef POK_APEX_ERROR_FAULT_RETRY_PROBE
  ++reporter_entries;
#else
  if (handler_completions == 1) {
    printf("[apex-error-fallback] Numeric worker was FAULTED before STOP\n");
    finish();
  }
#endif
#ifdef __sparc__
  unsigned quotient;
  asm volatile("udiv %1, %%g0, %0" : "=r"(quotient) : "r"(1U));
#else
  pok_division_by_zero_error();
#endif
  fail("faulting worker resumed", NO_ERROR);
#else
  APEX_BYTE message[MAX_ERROR_MESSAGE_SIZE] = {'P'};
  message[MAX_ERROR_MESSAGE_SIZE - 1] = 'Z';
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message), &rc);
#ifdef POK_APEX_ERROR_BACKLOG_PROBE
#if defined(POK_APEX_ERROR_BACKLOG_RESTART_PROBE)
  if (rc != NO_ERROR || !restarted || handler_completions != 1)
    fail("reporter did not complete fresh boot", rc);
  printf("[apex-error-fallback] %s restart cleared all queued reports\n",
         BACKLOG_RESTART_TITLE);
#elif defined(POK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE)
  if (rc != NO_ERROR || handler_completions != 5)
    fail("reporter resumed before full backlog drained", rc);
  printf("[apex-error-fallback] All four queued reports survived overflow in "
         "FIFO order\n");
#else
  if (rc != NO_ERROR || handler_completions != 3)
    fail("reporter resumed before backlog drained", rc);
  printf("[apex-error-fallback] Backlog drained in FIFO order across fresh "
         "handler entries\n");
#endif
#else
  if (rc != NO_ERROR || handler_completions != 1)
    fail("reporter resumed before handler completion", rc);
#ifdef POK_APEX_ERROR_UNREAD_PROBE
  printf(
      "[apex-error-fallback] Reporter resumed after unread error escalation\n");
#else
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message), &rc);
  if (rc != NO_ERROR || handler_completions != 2)
    fail("second handler dispatch", rc);
  printf("[apex-error-fallback] Handler resumed without a recursive process "
         "error\n");
#endif
#endif
  finish();
#endif
}

int main(void) {
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
  PARTITION_STATUS_TYPE partition;
  RETURN_CODE_TYPE boot_rc;
  GET_PARTITION_STATUS(&partition, &boot_rc);
  if (boot_rc != NO_ERROR)
    fail("query boot mode and cause", boot_rc);
  if (partition.OPERATING_MODE == BACKLOG_RESTART_MODE &&
      partition.START_CONDITION == HM_PARTITION_RESTART) {
    restarted = TRUE;
    printf("[apex-error-fallback] Fresh initializer observed HM %s restart\n",
           BACKLOG_RESTART_LABEL);
  } else if (partition.START_CONDITION != NORMAL_START) {
    fail("unexpected restart cause", boot_rc);
  }
#endif
  check_no_process_id("initializer GET_MY_ID");
  _Static_assert(FAULTED == 4, "Part 1-5 process-state representation");
  check_error_status_rejected();
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = report_error,
      .BASE_PRIORITY = 10,
      .PERIOD = REPORTER_PERIOD,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "reporter",
  };
  RETURN_CODE_TYPE rc;
  _Static_assert(MAX_ERROR_MESSAGE_SIZE == 128, "Part 1-5 C message size");
  APEX_BYTE report[MAX_ERROR_MESSAGE_SIZE + 1];
  for (unsigned int i = 0; i < sizeof(report); ++i)
    report[i] = '\n';
  REPORT_APPLICATION_MESSAGE(report, -1, &rc);
  if (rc != INVALID_PARAM)
    fail("report negative length", rc);
  REPORT_APPLICATION_MESSAGE(report, sizeof(report), &rc);
  if (rc != INVALID_PARAM)
    fail("report oversized length", rc);
  REPORT_APPLICATION_MESSAGE(report, MAX_ERROR_MESSAGE_SIZE, &rc);
  if (rc != NO_ERROR)
    fail("report maximum length", rc);
  raise_error('I');
  CREATE_ERROR_HANDLER(handle_error, 0, &rc);
  if (rc != INVALID_CONFIG)
    fail("zero handler stack", rc);
  CREATE_ERROR_HANDLER(handle_error, 16 * 1024 * 1024, &rc);
  if (rc != INVALID_CONFIG)
    fail("oversized handler stack", rc);
  CREATE_ERROR_HANDLER(handle_error, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != NO_ERROR)
    fail("create handler", rc);
  CREATE_PROCESS(&attr, &reporter, &rc);
  if (rc != NO_ERROR)
    fail("create process", rc);
  START(reporter, &rc);
  if (rc != NO_ERROR)
    fail("start reporter", rc);
  SET_PARTITION_MODE(NORMAL, &rc);
  if (rc != NO_ERROR)
    fail("enter NORMAL", rc);
  for (;;)
    ;
}
