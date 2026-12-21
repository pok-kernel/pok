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
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/queueing.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE reporter;
static QUEUING_PORT_ID_TYPE input_queue;

static bool_t queue_rejects_handler_wait(void) {
  APEX_BYTE payload[4];
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_QUEUING_MESSAGE(input_queue, 0, payload, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0)
    return FALSE;
  length = -1;
  RECEIVE_QUEUING_MESSAGE(input_queue, 1000000, payload, &length, &rc);
  return rc == INVALID_MODE && length == 0;
}

static void handler(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(1000000, &rc);
  if (rc != INVALID_MODE)
    return;
  TIMED_WAIT(0, &rc);
  if (rc != INVALID_MODE)
    return;
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_MODE)
    return;
  GET_ERROR_STATUS(&status, &rc);
  if (rc == NO_ERROR && status.ERROR_CODE == APPLICATION_ERROR &&
      status.FAILED_PROCESS_ID == reporter && status.FAILED_ADDRESS == 0 &&
      status.LENGTH == 3 && status.MESSAGE[0] == 'P' &&
      status.MESSAGE[1] == 'O' && status.MESSAGE[2] == 'K' &&
      queue_rejects_handler_wait()) {
    printf("[hm] application error attributed to worker\n");
#ifdef POK_APEX_WARM_RESTART_TEST
    SET_PARTITION_MODE(WARM_START, &rc);
    printf("[hm] warm restart returned unexpectedly\n");
#else
    pok_shutdown();
#endif
  }
  for (;;)
    asm volatile("nop");
}

static void report_error(void) {
  RETURN_CODE_TYPE rc;
  ERROR_STATUS_TYPE status;
#ifdef POK_APEX_WARM_RESTART_TEST
  SET_PARTITION_MODE(WARM_START, &rc);
  if (rc != INVALID_MODE)
    return;
#endif
  GET_ERROR_STATUS(&status, &rc);
  if (rc == INVALID_CONFIG && apex_application_report_checks()) {
    APEX_BYTE message[] = {'P', 'O', 'K'};
    RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message), &rc);
  }
  for (;;)
    asm volatile("nop");
}

int main(void) {
#ifdef POK_APEX_WARM_RESTART_TEST
  PARTITION_STATUS_TYPE partition;
  RETURN_CODE_TYPE init_rc;
  GET_PARTITION_STATUS(&partition, &init_rc);
  if (init_rc != NO_ERROR)
    return 1;
  if (partition.OPERATING_MODE == WARM_START &&
      partition.START_CONDITION == PARTITION_RESTART) {
    printf("[hm] public warm restart verified\n");
    pok_shutdown();
    return 1;
  }
  if (partition.START_CONDITION != NORMAL_START)
    return 1;
#endif
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)report_error,
      .STACK_SIZE = 2048,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .DEADLINE = SOFT,
      .NAME = "reporter",
  };
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_NAME_TYPE name = "datain";
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &input_queue, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_PROCESS(&attr, &reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ACTION)
    return 1;
  START(reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
