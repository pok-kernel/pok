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
#include <arch.h>
#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

#ifdef POK_APEX_COLD_RESTART_PROBE
#define REQUESTED_RESTART COLD_START
#else
#define REQUESTED_RESTART WARM_START
#endif

static PROCESS_ID_TYPE reporter;
char *pok_blackboards_names[] = {"handler-board"};
static BLACKBOARD_ID_TYPE board;

static void handler(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_ERROR_STATUS(&status, &rc);
  if (rc == NO_ERROR && status.ERROR_CODE == NUMERIC_ERROR &&
      status.FAILED_PROCESS_ID == reporter && status.LENGTH == 0) {
    if (!apex_blackboard_check_ineligible_reader(board)) {
      printf("[numeric] blackboard read eligibility check failed\n");
      pok_shutdown();
      return;
    }
    printf("[numeric] divide attributed to worker\n");
    SET_PARTITION_MODE(REQUESTED_RESTART, &rc);
  }
  printf("[numeric] handler failed or WARM_START returned\n");
  pok_shutdown();
}

static void report_error(void) {
  printf("[numeric] before divide\n");
#ifdef __riscv
  pok_division_by_zero_error();
#else
  int result;
  int numerator = 7, denominator = 0;
  asm volatile("sdiv %0, %1, %2"
               : "=r"(result)
               : "r"(numerator), "r"(denominator));
  printf("[numeric] divide returned %d\n", result);
#endif
  pok_shutdown();
}

int main(void) {
  PARTITION_STATUS_TYPE start;
  RETURN_CODE_TYPE start_rc;
  GET_PARTITION_STATUS(&start, &start_rc);
  if (start_rc != NO_ERROR || start.NUM_ASSIGNED_CORES != 1) {
    printf("Unexpected APEX assigned core count\n");
    return 1;
  }
  if (start.START_CONDITION == HM_PARTITION_RESTART &&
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
  if (partition.OPERATING_MODE == REQUESTED_RESTART &&
      partition.START_CONDITION == PARTITION_RESTART) {
    SET_PARTITION_MODE(WARM_START, &init_rc);
    if (init_rc != INVALID_MODE) {
      printf("Unexpected APEX warm restart from initialization\n");
      return 1;
    }
#ifdef POK_APEX_COLD_RESTART_PROBE
    printf("[hm] public cold restart verified\n");
#else
    printf("[hm] public warm restart verified\n");
#endif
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
  BLACKBOARD_NAME_TYPE board_name = "handler-board";
  CREATE_BLACKBOARD(board_name, 1, &board, &rc);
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
