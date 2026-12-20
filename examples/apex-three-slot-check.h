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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_EXAMPLES_APEX_THREE_SLOT_CHECK_H
#define POK_EXAMPLES_APEX_THREE_SLOT_CHECK_H

#include "apex-worker-check.h"
#include <arinc653/event.h>
#include <arinc653/time.h>

char *pok_arinc653_events_names[] = {"ready"};

static void (*apex_three_slot_entry)(void);
static volatile bool_t helper_ran;
static void helper(void) {
  helper_ran = TRUE;
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(1000000000, &rc);
  for (;;)
    asm volatile("nop");
}

static void check_workers(void) {
  if (!helper_ran) {
    printf("Second worker never ran\n");
    for (;;)
      asm volatile("nop");
  }
  apex_three_slot_entry();
}

static inline int apex_run_three_slots(void (*entry)(void)) {
  apex_three_slot_entry = entry;
  EVENT_NAME_TYPE name = "ready";
  EVENT_ID_TYPE event;
  RETURN_CODE_TYPE event_rc;
  CREATE_EVENT(name, &event, &event_rc);
  if (event_rc != NO_ERROR) {
    printf("CREATE_EVENT failed: %d\n", event_rc);
    return 1;
  }
  CREATE_EVENT(name, &event, &event_rc);
  if (event_rc != NO_ACTION)
    return 1;
  WAIT_EVENT(event, 0, &event_rc);
  if (event_rc != NOT_AVAILABLE)
    return 1;
  SET_EVENT(event, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(event, 0, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(event, 0, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  RESET_EVENT(event, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(event, 0, &event_rc);
  if (event_rc != NOT_AVAILABLE)
    return 1;

  PROCESS_ATTRIBUTE_TYPE attr = {
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)helper,
      .STACK_SIZE = 2048,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .NAME = "helper",
  };
  PROCESS_ATTRIBUTE_TYPE first = attr;
  first.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)check_workers;
  first.BASE_PRIORITY = 9;
  first.NAME[0] = 'w';
  PROCESS_ID_TYPE ids[2];
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, &ids[0], &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_PROCESS(&first, &ids[1], &rc);
  if (rc != NO_ERROR || ids[0] == ids[1])
    return 1;
  START(ids[1], &rc);
  if (rc != NO_ERROR)
    return 1;
  START(ids[0], &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}

#endif
