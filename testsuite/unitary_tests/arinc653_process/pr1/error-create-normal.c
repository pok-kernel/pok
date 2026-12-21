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

#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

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

static void unexpected_handler(void) { fail("unexpected handler", NO_ERROR); }

static void check_create(void) {
  PARTITION_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&status, &rc);
  if (rc != NO_ERROR || status.OPERATING_MODE != NORMAL)
    fail("worker mode", rc);
  CREATE_ERROR_HANDLER(unexpected_handler, POK_DEFAULT_STACK_SIZE, &rc);
  if (rc != INVALID_MODE)
    fail("new handler in NORMAL", rc);
  printf("[apex-error-fallback] New handler rejected in NORMAL\n");
  APEX_BYTE message[MAX_ERROR_MESSAGE_SIZE + 1] = {0};
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, -1, &rc);
  if (rc != INVALID_PARAM)
    fail("raise with negative length", rc);
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message), &rc);
  if (rc != INVALID_PARAM)
    fail("raise with oversized length", rc);
  RAISE_APPLICATION_ERROR(NUMERIC_ERROR, message, 1, &rc);
  if (rc != INVALID_PARAM)
    fail("raise with non-application error code", rc);
#ifdef POK_APEX_ERROR_MODULE_PROBE
  message[0] = 'M';
  message[2] = '!';
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, 3, &rc);
#else
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, 0, &rc);
#endif
#ifdef POK_APEX_ERROR_HM_RESTART_PROBE
  fail("old reporter returned after HM restart", rc);
#elif defined(POK_APEX_ERROR_MODULE_SHUTDOWN_PROBE)
  fail("reporter returned after module shutdown", rc);
#else
  if (rc != NO_ERROR)
    fail("raise without process handler", rc);
  finish();
#endif
}

int main(void) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = check_create,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "creator",
  };
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
#ifdef POK_APEX_ERROR_HM_RESTART_PROBE
  PARTITION_STATUS_TYPE status;
  GET_PARTITION_STATUS(&status, &rc);
  if (rc != NO_ERROR)
    fail("read restart status", rc);
  if (status.START_CONDITION == HM_PARTITION_RESTART) {
#ifdef POK_APEX_ERROR_HM_COLD_RESTART_PROBE
    const OPERATING_MODE_TYPE expected = COLD_START;
#else
    const OPERATING_MODE_TYPE expected = WARM_START;
#endif
    if (status.OPERATING_MODE != expected)
      fail("HM restart mode", rc);
    printf("[apex-error-fallback] Fresh initializer verified HM %s restart\n",
           expected == WARM_START ? "warm" : "cold");
    finish();
  }
  if (status.START_CONDITION != NORMAL_START)
    fail("unexpected restart cause", rc);
#endif
  CREATE_PROCESS(&attr, &id, &rc);
  if (rc != NO_ERROR)
    fail("create worker", rc);
  START(id, &rc);
  if (rc != NO_ERROR)
    fail("start worker", rc);
  SET_PARTITION_MODE(NORMAL, &rc);
  if (rc != NO_ERROR)
    fail("enter NORMAL", rc);
  for (;;)
    ;
}
