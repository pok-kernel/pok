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

char *pok_arinc653_semaphores_names[] = {"test", "late", "zero", "priority"};

static SEMAPHORE_ID_TYPE id, priority_sem;
static SEMAPHORE_ID_TYPE ordering_sem = -1;
static PROCESS_ID_TYPE ordering_peer, raised_peer;
static volatile PROCESS_ID_TYPE granted = -1;
static volatile int ready_for_signal;
static volatile int waiter_returned;
static PROCESS_ID_TYPE waiter_id;
static bool_t expiry_probe;
static volatile RETURN_CODE_TYPE expiry_result;

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  if (ordering_sem >= 0) {
    PROCESS_ID_TYPE self;
    GET_MY_ID(&self, &rc);
    if (rc != NO_ERROR)
      return;
    if (self == raised_peer) {
      SET_PRIORITY(self, 11, &rc);
      if (rc != NO_ERROR)
        return;
    }
    WAIT_SEMAPHORE(ordering_sem, -2, &rc);
    if (rc != NO_ERROR)
      return;
    granted = self;
    STOP_SELF();
    return;
  }
  if (expiry_probe) {
    WAIT_SEMAPHORE(id, 20000000, &rc);
    expiry_result = rc;
    STOP_SELF();
    return;
  }
  WAIT_SEMAPHORE(id, 2000000, &rc);
  if (rc == TIMED_OUT) {
    ready_for_signal = 1;
    WAIT_SEMAPHORE(id, 4294967296001LL, &rc);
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

static bool_t start_ordering_waiter(PROCESS_ID_TYPE peer) {
  RETURN_CODE_TYPE rc;
  START(peer, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(peer, &status, &rc);
  return rc == NO_ERROR && status.PROCESS_STATE == WAITING &&
         status.CURRENT_PRIORITY == (peer == raised_peer ? 11 : 10);
}

static bool_t verify_grant(SEMAPHORE_ID_TYPE target, PROCESS_ID_TYPE expected) {
  RETURN_CODE_TYPE rc;
  granted = -1;
  SIGNAL_SEMAPHORE(target, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  return rc == NO_ERROR && granted == expected;
}

static bool_t verify_order(SEMAPHORE_ID_TYPE target, PROCESS_ID_TYPE raised,
                           PROCESS_ID_TYPE expected) {
  // Start the higher ID first, regardless of which worker should get the token.
  ordering_sem = target;
  raised_peer = raised;
  return start_ordering_waiter(ordering_peer) &&
         start_ordering_waiter(waiter_id) && verify_grant(target, expected) &&
         verify_grant(target,
                      expected == ordering_peer ? waiter_id : ordering_peer);
}

static bool_t check_waiter_expiry(void) {
  RETURN_CODE_TYPE rc;
  SEMAPHORE_STATUS_TYPE status;
  expiry_probe = TRUE;
  expiry_result = NO_ERROR;
  START(waiter_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  SUSPEND(waiter_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_SEMAPHORE_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.WAITING_PROCESSES != 1)
    return FALSE;
  TIMED_WAIT(25000000, &rc);
  if (rc != NO_ERROR || expiry_result != NO_ERROR)
    return FALSE;
  GET_SEMAPHORE_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.CURRENT_VALUE != 0 ||
      status.MAXIMUM_VALUE != 1 || status.WAITING_PROCESSES != 0)
    return FALSE;
  RESUME(waiter_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  expiry_probe = FALSE;
  return rc == NO_ERROR && expiry_result == TIMED_OUT;
}

static void signaler(void) {
  RETURN_CODE_TYPE rc;
  SEMAPHORE_NAME_TYPE late = "late";
  SEMAPHORE_ID_TYPE rejected = -1;
  CREATE_SEMAPHORE(late, 0, 1, FIFO, &rejected, &rc);
  if (rc != INVALID_MODE || rejected != -1)
    return;
  if (!verify_order(id, waiter_id, ordering_peer) ||
      !verify_order(priority_sem, waiter_id, waiter_id) ||
      !verify_order(priority_sem, -1, ordering_peer)) {
    printf("[semaphore] competing waiter order failed\n");
    return;
  }
  ordering_sem = -1;
  if (!check_waiter_expiry()) {
    printf("[semaphore] suspended waiter expiry status failed\n");
    return;
  }
  START(waiter_id, &rc);
  if (rc != NO_ERROR)
    return;
  for (int i = 0; i < 20; ++i) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      break;
    if (ready_for_signal) {
      SEMAPHORE_STATUS_TYPE snapshot;
      GET_SEMAPHORE_STATUS(id, &snapshot, &rc);
      if (rc != NO_ERROR || snapshot.CURRENT_VALUE != 0 ||
          snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 1)
        break;
#ifdef POK_APEX_SEM_STOP_TEST
      STOP(waiter_id, &rc);
      if (rc != NO_ERROR)
        break;
      GET_SEMAPHORE_STATUS(id, &snapshot, &rc);
      if (rc != NO_ERROR || snapshot.CURRENT_VALUE != 0 ||
          snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 0)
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
      GET_SEMAPHORE_STATUS(id, &snapshot, &rc);
      if (rc != NO_ERROR || snapshot.CURRENT_VALUE != 0 ||
          snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 0)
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
  SEMAPHORE_NAME_TYPE zero_name = "zero";
  SEMAPHORE_ID_TYPE zero_id = -1;
  CREATE_SEMAPHORE(zero_name, 0, -1, FIFO, &zero_id, &rc);
  if (rc != INVALID_PARAM || zero_id != -1)
    return 1;
  CREATE_SEMAPHORE(zero_name, 0, 0, FIFO, &zero_id, &rc);
  if (rc != NO_ERROR || zero_id < 0)
    return 1;
  SIGNAL_SEMAPHORE(zero_id, &rc);
  if (rc != NO_ACTION)
    return 1;
  WAIT_SEMAPHORE(zero_id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  SEMAPHORE_ID_TYPE found = -1;
  GET_SEMAPHORE_ID(name, &found, &rc);
  if (rc != INVALID_CONFIG || found != -1)
    return 1;
  CREATE_SEMAPHORE(name, 2, 1, FIFO, &id, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SEMAPHORE_STATUS_TYPE snapshot;
  GET_SEMAPHORE_STATUS(id, &snapshot, &rc);
  if (rc != NO_ERROR || snapshot.CURRENT_VALUE != 1 ||
      snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 0)
    return 1;
  GET_SEMAPHORE_STATUS(-1, &snapshot, &rc);
  if (rc != INVALID_PARAM || snapshot.CURRENT_VALUE != 1 ||
      snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 0)
    return 1;
  GET_SEMAPHORE_ID(name, &found, &rc);
  if (rc != NO_ERROR || found != id)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ACTION)
    return 1;
  GET_SEMAPHORE_STATUS(id, &snapshot, &rc);
  if (rc != NO_ERROR || snapshot.CURRENT_VALUE != 1 ||
      snapshot.MAXIMUM_VALUE != 1 || snapshot.WAITING_PROCESSES != 0)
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
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ERROR)
    return 1;
  WAIT_SEMAPHORE(id, 0x7fffffffffffffffLL, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  SEMAPHORE_NAME_TYPE priority_name = "priority";
  CREATE_SEMAPHORE(priority_name, 0, 1, PRIORITY, &priority_sem, &rc);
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
  attr.NAME[0] = 'o';
  CREATE_PROCESS(&attr, &ordering_peer, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)signaler;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 's';
  CREATE_PROCESS(&attr, &h, &rc);
  if (rc != NO_ERROR)
    return 1;
  waiter_id = w;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
