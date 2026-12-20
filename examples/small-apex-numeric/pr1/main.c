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
#include <core/shutdown.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE reporter;

static void handler(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  if (rc == NO_ERROR && status.ERROR_CODE == NUMERIC_ERROR &&
      status.FAILED_PROCESS_ID == reporter && status.LENGTH == 0) {
    printf("[numeric] divide attributed to worker\n");
    SET_PARTITION_MODE(WARM_START, &rc);
  }
  printf("[numeric] handler failed or WARM_START returned\n");
  pok_shutdown();
}

static void report_error(void) {
  int result;
  int numerator = 7, denominator = 0;
  printf("[numeric] before divide\n");
#ifdef __riscv
  asm volatile("div %0, %1, %2"
               : "=r"(result)
               : "r"(numerator), "r"(denominator));
#else
  asm volatile("sdiv %0, %1, %2"
               : "=r"(result)
               : "r"(numerator), "r"(denominator));
#endif
  printf("[numeric] divide returned %d\n", result);
  pok_shutdown();
}

int main(void) {
  PARTITION_STATUS_TYPE start;
  RETURN_CODE_TYPE start_rc;
  GET_PARTITION_STATUS(&start, &start_rc);
  if (start_rc == NO_ERROR && start.START_CONDITION == HM_PARTITION_RESTART &&
      start.OPERATING_MODE != WARM_START) {
    printf("[numeric] cold recovery without handler\n");
    pok_shutdown();
  }

#ifdef POK_APEX_WARM_RESTART_TEST
  PARTITION_STATUS_TYPE partition;
  RETURN_CODE_TYPE init_rc;
  GET_PARTITION_STATUS(&partition, &init_rc);
  if (init_rc != NO_ERROR)
    return 1;
  if (partition.OPERATING_MODE == WARM_START &&
      partition.START_CONDITION == HM_PARTITION_RESTART) {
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
