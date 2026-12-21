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

#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/semaphore.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_arinc653_semaphores_names[] = {"test"};

static SEMAPHORE_ID_TYPE id;
static volatile int ready_for_signal;
static volatile int waiter_returned;
static PROCESS_ID_TYPE waiter_id;

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(id, 2000000, &rc);
  if (rc == TIMED_OUT) {
    ready_for_signal = 1;
    WAIT_SEMAPHORE(id, INFINITE_TIME_VALUE, &rc);
    waiter_returned = 1;
    if (rc == NO_ERROR) {
      WAIT_SEMAPHORE(id, 0, &rc);
      if (rc != NOT_AVAILABLE)
        return;
      printf("[semaphore] suspended grant verified\n");
      pok_shutdown();
    }
  }
  for (;;)
    asm volatile("nop");
}

static void signaler(void) {
  RETURN_CODE_TYPE rc;
  for (int i = 0; i < 20; ++i) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      break;
    if (ready_for_signal) {
#ifdef POK_APEX_SEM_STOP_TEST
      STOP(waiter_id, &rc);
      if (rc != NO_ERROR)
        break;
      SIGNAL_SEMAPHORE(id, &rc);
      if (rc != NO_ERROR)
        break;
      TIMED_WAIT(1000000, &rc);
      if (rc != NO_ERROR || waiter_returned)
        break;
      WAIT_SEMAPHORE(id, 0, &rc);
      if (rc != NO_ERROR)
        break;
      WAIT_SEMAPHORE(id, 0, &rc);
      if (rc != NOT_AVAILABLE)
        break;
      printf("[semaphore] stopped waiter cancellation verified\n");
      pok_shutdown();
#else
      RESUME(waiter_id, &rc);
      if (rc != NO_ACTION)
        break;
      PROCESS_STATUS_TYPE status;
      GET_PROCESS_STATUS(waiter_id, &status, &rc);
      if (rc != NO_ERROR || waiter_returned || status.PROCESS_STATE != WAITING)
        break;
      SUSPEND(waiter_id, &rc);
      if (rc != NO_ERROR)
        break;
      SIGNAL_SEMAPHORE(id, &rc);
      if (rc != NO_ERROR)
        break;
      TIMED_WAIT(1000000, &rc);
      if (rc != NO_ERROR || waiter_returned)
        break;
      RESUME(waiter_id, &rc);
      if (rc == NO_ERROR)
        TIMED_WAIT(1000000000, &rc);
#endif
      break;
    }
  }
  for (;;)
    asm volatile("nop");
}

int main(void) {
  SEMAPHORE_NAME_TYPE name = "test";
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(0, 0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  SIGNAL_SEMAPHORE(0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CREATE_SEMAPHORE(name, 2, 1, FIFO, &id, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ACTION)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ERROR)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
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
  PROCESS_ID_TYPE w, h;
  CREATE_PROCESS(&attr, &w, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)signaler;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 's';
  CREATE_PROCESS(&attr, &h, &rc);
  if (rc != NO_ERROR)
    return 1;
  waiter_id = w;
  START(w, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
