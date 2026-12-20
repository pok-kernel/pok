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

#include <arinc653/event.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_arinc653_events_names[] = {"ready"};
static EVENT_ID_TYPE ready_event;
static volatile unsigned int entered, released;
static PROCESS_ID_TYPE ids[3];

static void waiter(unsigned int bit) {
  RETURN_CODE_TYPE rc;
  entered |= bit;
  WAIT_EVENT(ready_event, INFINITE_TIME_VALUE, &rc);
  if (rc == NO_ERROR)
    released |= bit;
  STOP_SELF();
  for (;;)
    asm volatile("nop");
}

static void first_waiter(void) { waiter(1); }
static void second_waiter(void) { waiter(2); }

static void helper(void) {
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || entered != 3 || released != 0)
    goto failed;
  for (unsigned int i = 1; i < 3; ++i) {
    PROCESS_STATUS_TYPE status;
    GET_PROCESS_STATUS(ids[i], &status, &rc);
    if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
      goto failed;
  }
  SET_EVENT(ready_event, &rc);
  if (rc != NO_ERROR)
    goto failed;
  RESET_EVENT(ready_event, &rc);
  if (rc != NO_ERROR || released != 0)
    goto failed;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || released != 3)
    goto failed;
  printf("[event] one signal released both blocked waiters\n");
  pok_shutdown();
failed:
  printf("[event] FAILED: broadcast\n");
  pok_shutdown();
}

int main(void) {
  RETURN_CODE_TYPE rc;
  EVENT_NAME_TYPE name = "ready";
  CREATE_EVENT(name, &ready_event, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = helper,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = "signaler",
  };
  {
    CREATE_PROCESS(&attr, &ids[0], &rc);
    if (rc != NO_ERROR)
      return 1;
    attr.ENTRY_POINT = first_waiter;
    attr.BASE_PRIORITY = 9;
    attr.NAME[0] = 'a';
    CREATE_PROCESS(&attr, &ids[1], &rc);
    if (rc != NO_ERROR)
      return 1;
    attr.ENTRY_POINT = second_waiter;
    attr.NAME[0] = 'b';
    CREATE_PROCESS(&attr, &ids[2], &rc);
    if (rc != NO_ERROR)
      return 1;
  }
  for (unsigned int i = 0; i < 3; ++i) {
    START(ids[i], &rc);
    if (rc != NO_ERROR)
      return 1;
  }
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
