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

#include "../../../testsuite/unitary_tests/apex-queue-handler-send-check.h"
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE reporter;
static QUEUING_PORT_ID_TYPE port;

static void handler(void) {
  ERROR_STATUS_TYPE error;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&error, &rc);
  if (rc == NO_ERROR && error.ERROR_CODE == APPLICATION_ERROR &&
      error.FAILED_PROCESS_ID == reporter) {
    const char *failure = apex_queue_handler_send_check(port);
    if (failure == 0)
      printf("[hm] framed queue sends from error handler verified\n");
    else
      printf("[hm] %s\n", failure);
  }
  pok_shutdown();
}

static void trigger_handler(void) {
  APEX_BYTE reason = 'S';
  RETURN_CODE_TYPE rc;
  RAISE_APPLICATION_ERROR(APPLICATION_ERROR, &reason, 1, &rc);
  if (rc == NO_ERROR)
    STOP_SELF();
  pok_shutdown();
}

int main(void) {
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_NAME_TYPE name = "dataout";
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &port, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = trigger_handler,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = 2048,
      .DEADLINE = SOFT,
      .NAME = "reporter",
  };
  CREATE_PROCESS(&attr, &reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER(handler, 2048, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
