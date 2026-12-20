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

#include "../../../testsuite/unitary_tests/apex-blackboard-read-check.h"
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_blackboards_names[] = {"test"};
static BLACKBOARD_ID_TYPE id;
static PROCESS_ID_TYPE reader_id;
static volatile int ready_for_display;
#ifdef POK_APEX_BLACKBOARD_SUSPEND_TEST
static volatile int resume_requested;
#endif

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = 0;
  uint32_t value = 0;
  SYSTEM_TIME_TYPE started, ended;
  RETURN_CODE_TYPE clock_rc;
  GET_TIME(&started, &clock_rc);
  if (clock_rc != NO_ERROR) {
    printf("[blackboard] initial clock read failed\n");
    pok_shutdown();
    for (;;)
      ;
  }
  READ_BLACKBOARD(id, 2000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  GET_TIME(&ended, &clock_rc);
  if (clock_rc != NO_ERROR || ended - started < 2000000) {
    printf("[blackboard] finite read returned before its deadline\n");
    pok_shutdown();
    for (;;)
      ;
  }
  if (rc != TIMED_OUT) {
    printf("[blackboard] timeout returned %d, expected TIMED_OUT\n", rc);
    pok_shutdown();
    for (;;)
      ;
  }
  ready_for_display = 1;
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
  (void)apex_blackboard_read_matches(id, INFINITE_TIME_VALUE, 42);
  printf("[blackboard] stopped reader ran again\n");
#elif defined(POK_APEX_BLACKBOARD_SUSPEND_TEST)
  const bool_t matched =
      apex_blackboard_read_matches(id, INFINITE_TIME_VALUE, 42);
  if (!resume_requested)
    printf("[blackboard] suspended reader ran before RESUME\n");
  else if (!matched)
    printf("[blackboard] resumed reader did not receive display\n");
  else
    printf("[blackboard] suspended reader resumed with displayed value\n");
#else
  if (apex_blackboard_read_matches(id, INFINITE_TIME_VALUE, 42))
    printf("[blackboard] timeout and blocking wakeup verified\n");
  else
    printf("[blackboard] blocking read did not return the displayed value\n");
#endif
  pok_shutdown();
  for (;;)
    ;
}

static void signaler(void) {
  RETURN_CODE_TYPE rc;
  for (int i = 0; i < 20; ++i) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      break;
    if (ready_for_display) {
      PROCESS_STATUS_TYPE status;
      GET_PROCESS_STATUS(0, &status, &rc);
      if (rc != INVALID_PARAM) {
        printf("[blackboard] invalid reader status ID accepted\n");
        pok_shutdown();
        for (;;)
          ;
      }
      GET_PROCESS_STATUS(reader_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING) {
        printf("[blackboard] reader was not waiting before display\n");
        pok_shutdown();
        for (;;)
          ;
      }
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
      STOP(reader_id, &rc);
      if (rc != NO_ERROR) {
        printf("[blackboard] STOP rejected blocked reader\n");
        pok_shutdown();
        for (;;)
          ;
      }
#elif defined(POK_APEX_BLACKBOARD_SUSPEND_TEST)
      SUSPEND(reader_id, &rc);
      if (rc != NO_ERROR) {
        printf("[blackboard] SUSPEND rejected blocked reader\n");
        pok_shutdown();
        for (;;)
          ;
      }
#endif
      uint32_t value = 42;
      DISPLAY_BLACKBOARD(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
      if (rc == NO_ERROR) {
        TIMED_WAIT(2000000, &rc);
        if (rc == NO_ERROR) {
          GET_PROCESS_STATUS(reader_id, &status, &rc);
          if (rc == NO_ERROR && status.PROCESS_STATE == DORMANT &&
              apex_blackboard_read_matches(id, 0, 42))
            printf("[blackboard] stopped reader cancellation verified\n");
        }
      }
      pok_shutdown();
#elif defined(POK_APEX_BLACKBOARD_SUSPEND_TEST)
      if (rc == NO_ERROR) {
        TIMED_WAIT(2000000, &rc);
        if (rc == NO_ERROR) {
          GET_PROCESS_STATUS(reader_id, &status, &rc);
          if (rc == NO_ERROR && status.PROCESS_STATE == WAITING) {
            resume_requested = 1;
            RESUME(reader_id, &rc);
            if (rc == NO_ERROR)
              TIMED_WAIT(1000000000, &rc);
          }
        }
      }
      printf("[blackboard] failed to resume suspended reader\n");
      pok_shutdown();
#else
      if (rc == NO_ERROR)
        TIMED_WAIT(1000000000, &rc);
#endif
      break;
    }
  }
  for (;;)
    ;
}

int main(void) {
  BLACKBOARD_NAME_TYPE name = "test";
  RETURN_CODE_TYPE rc;
  CREATE_BLACKBOARD(name, sizeof(uint32_t), &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)waiter,
      .STACK_SIZE = 2048,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .DEADLINE = SOFT,
      .NAME = "waiter",
  };
  PROCESS_ID_TYPE h;
  CREATE_PROCESS(&attr, &reader_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)signaler;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 's';
  CREATE_PROCESS(&attr, &h, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(reader_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
