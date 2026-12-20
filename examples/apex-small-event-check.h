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

#ifndef POK_EXAMPLES_APEX_SMALL_EVENT_CHECK_H
#define POK_EXAMPLES_APEX_SMALL_EVENT_CHECK_H

#include "apex-worker-check.h"
#include <arinc653/event.h>
#include <arinc653/time.h>

char *pok_arinc653_events_names[] = {"ready"};

static void (*apex_three_slot_entry)(void);
static EVENT_ID_TYPE ready_event;
#ifdef POK_APEX_EVENT_SUSPEND_TEST
static PROCESS_ID_TYPE suspended_waiter;
static volatile bool_t suspend_entered;
static volatile bool_t suspend_completed;
static volatile bool_t suspend_returned;
#ifdef POK_APEX_EVENT_SUSPEND_EXPIRY_TEST
#include <core/shutdown.h>
#ifndef POK_APEX_EVENT_RESUME_PENDING_TEST
enum { EVENT_SUSPEND_TIMEOUT_NS = 3000000 };
static volatile SYSTEM_TIME_TYPE suspend_deadline;
#endif
#endif
static void helper(void) {
  RETURN_CODE_TYPE rc;
  for (unsigned attempt = 0; attempt < 20; ++attempt) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      break;
    if (!suspend_entered)
      continue;
    SUSPEND(suspended_waiter, &rc);
    if (rc != NO_ERROR)
      break;
#if defined(POK_APEX_EVENT_RESUME_PENDING_TEST)
    RESUME(suspended_waiter, &rc);
    if (rc != NO_ERROR)
      break;
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR || suspend_returned)
      break;
    PROCESS_STATUS_TYPE status;
    GET_PROCESS_STATUS(suspended_waiter, &status, &rc);
    if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
      break;
    SET_EVENT(ready_event, &rc);
    if (rc != NO_ERROR)
      break;
    RESET_EVENT(ready_event, &rc);
    if (rc != NO_ERROR)
      break;
#else
#if defined(POK_APEX_EVENT_SUSPEND_GRANT_TEST)
    SYSTEM_TIME_TYPE now;
    GET_TIME(&now, &rc);
    if (rc != NO_ERROR || now >= suspend_deadline)
      break;
#elif defined(POK_APEX_EVENT_SUSPEND_EXPIRY_TEST)
    SYSTEM_TIME_TYPE now;
    do {
      GET_TIME(&now, &rc);
      if (rc != NO_ERROR || suspend_returned)
        break;
    } while (now <= suspend_deadline);
    if (rc != NO_ERROR || suspend_returned)
      break;
#endif
    SET_EVENT(ready_event, &rc);
    if (rc != NO_ERROR)
      break;
    RESET_EVENT(ready_event, &rc);
    if (rc != NO_ERROR)
      break;
#ifdef POK_APEX_EVENT_SUSPEND_GRANT_TEST
    do {
      GET_TIME(&now, &rc);
    } while (rc == NO_ERROR && !suspend_returned && now <= suspend_deadline);
    if (rc != NO_ERROR || suspend_returned)
      break;
#endif
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR || suspend_returned)
      break;
    RESUME(suspended_waiter, &rc);
    if (rc != NO_ERROR)
      break;
#endif
    TIMED_WAIT(1000000, &rc);
    if (rc == NO_ERROR && suspend_completed) {
#ifdef POK_APEX_EVENT_SUSPEND_EXPIRY_TEST
#if defined(POK_APEX_EVENT_RESUME_PENDING_TEST)
      printf("[event] resumed waiter remained blocked until signal\n");
#elif defined(POK_APEX_EVENT_SUSPEND_GRANT_TEST)
      printf("[event] pre-deadline suspended grant survived expiry\n");
#else
      printf("[event] suspended wait deadline verified\n");
#endif
      pok_shutdown();
#else
      apex_three_slot_entry();
#endif
    }
    break;
  }
  printf("Unexpected APEX event suspension result\n");
  for (;;)
    asm volatile("nop");
}

static void check_workers(void) {
  RETURN_CODE_TYPE rc;
#if defined(POK_APEX_EVENT_SUSPEND_EXPIRY_TEST) &&                             \
    !defined(POK_APEX_EVENT_RESUME_PENDING_TEST)
  SYSTEM_TIME_TYPE now;
  GET_TIME(&now, &rc);
  if (rc != NO_ERROR)
    return;
  suspend_deadline = now + EVENT_SUSPEND_TIMEOUT_NS;
#endif
  suspend_entered = TRUE;
#if defined(POK_APEX_EVENT_SUSPEND_EXPIRY_TEST) &&                             \
    !defined(POK_APEX_EVENT_RESUME_PENDING_TEST)
  WAIT_EVENT(ready_event, EVENT_SUSPEND_TIMEOUT_NS, &rc);
#ifdef POK_APEX_EVENT_SUSPEND_GRANT_TEST
  suspend_completed = rc == NO_ERROR;
#else
  suspend_completed = rc == TIMED_OUT;
#endif
#else
  WAIT_EVENT(ready_event, INFINITE_TIME_VALUE, &rc);
  suspend_completed = rc == NO_ERROR;
#endif
  suspend_returned = TRUE;
  WAIT_EVENT(ready_event, INFINITE_TIME_VALUE, &rc);
  for (;;)
    asm volatile("nop");
}
#else
static volatile bool_t helper_ran;
static volatile bool_t waiter_entered;
static volatile bool_t pulse_complete;
static volatile bool_t indefinite_entered;
static volatile bool_t indefinite_pulse_complete;
#ifdef POK_APEX_EVENT_STOP_TEST
static PROCESS_ID_TYPE stopped_waiter;
static volatile bool_t stop_entered;
static volatile bool_t stopped_waiter_ran;

static bool_t stop_blocked_peer(void) {
  RETURN_CODE_TYPE rc;
  for (unsigned attempt = 0; attempt < 20; ++attempt) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      return FALSE;
    if (stop_entered) {
      STOP(stopped_waiter, &rc);
      if (rc != NO_ERROR)
        return FALSE;
      STOP(stopped_waiter, &rc);
      if (rc != NO_ACTION)
        return FALSE;
      SET_EVENT(ready_event, &rc);
      if (rc != NO_ERROR)
        return FALSE;
      TIMED_WAIT(1000000, &rc);
      if (rc != NO_ERROR || stopped_waiter_ran)
        return FALSE;
      apex_three_slot_entry();
      return TRUE;
    }
  }
  return FALSE;
}

#endif
static bool_t pulse_after(const volatile bool_t *entered) {
  RETURN_CODE_TYPE rc;
  for (unsigned attempt = 0; attempt < 20; ++attempt) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      return FALSE;
    if (*entered) {
      SET_EVENT(ready_event, &rc);
      if (rc != NO_ERROR)
        return FALSE;
      RESET_EVENT(ready_event, &rc);
      return rc == NO_ERROR;
    }
  }
  return FALSE;
}

static void helper(void) {
  helper_ran = TRUE;
  pulse_complete = pulse_after(&waiter_entered);
  if (pulse_complete)
    indefinite_pulse_complete = pulse_after(&indefinite_entered);
#ifdef POK_APEX_EVENT_STOP_TEST
  if (indefinite_pulse_complete)
    stop_blocked_peer();
#endif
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
  RETURN_CODE_TYPE rc;
  waiter_entered = TRUE;
  WAIT_EVENT(ready_event, 20000000, &rc);
  if (rc == NO_ERROR && pulse_complete) {
    WAIT_EVENT(ready_event, 0, &rc);
    if (rc == NOT_AVAILABLE) {
      SYSTEM_TIME_TYPE before, after;
      GET_TIME(&before, &rc);
      if (rc == NO_ERROR) {
        WAIT_EVENT(ready_event, 1000000, &rc);
        if (rc == TIMED_OUT) {
          GET_TIME(&after, &rc);
          if (rc == NO_ERROR && after - before >= 1000000) {
            indefinite_entered = TRUE;
            WAIT_EVENT(ready_event, INFINITE_TIME_VALUE, &rc);
            if (rc == NO_ERROR && indefinite_pulse_complete) {
#ifdef POK_APEX_EVENT_STOP_TEST
              stop_entered = TRUE;
              WAIT_EVENT(ready_event, INFINITE_TIME_VALUE, &rc);
              stopped_waiter_ran = TRUE;
              printf("Stopped event waiter ran unexpectedly\n");
              for (;;)
                asm volatile("nop");
#else
              apex_three_slot_entry();
#endif
            }
          }
        }
      }
    }
  }
  printf("Unexpected finite APEX event behavior: %d\n", rc);
  for (;;)
    asm volatile("nop");
}

#endif

static inline int apex_run_three_slots(void (*entry)(void)) {
  apex_three_slot_entry = entry;
  EVENT_NAME_TYPE name = "ready";
  RETURN_CODE_TYPE event_rc;
  CREATE_EVENT(name, &ready_event, &event_rc);
  if (event_rc != NO_ERROR) {
    printf("CREATE_EVENT failed: %d\n", event_rc);
    return 1;
  }
  CREATE_EVENT(name, &ready_event, &event_rc);
  if (event_rc != NO_ACTION)
    return 1;
  WAIT_EVENT(ready_event, 0, &event_rc);
  if (event_rc != NOT_AVAILABLE)
    return 1;
  SET_EVENT(ready_event, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(ready_event, 0, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(ready_event, 0, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  RESET_EVENT(ready_event, &event_rc);
  if (event_rc != NO_ERROR)
    return 1;
  WAIT_EVENT(ready_event, 0, &event_rc);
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
#ifdef POK_APEX_EVENT_STOP_TEST
  stopped_waiter = ids[1];
#endif
#ifdef POK_APEX_EVENT_SUSPEND_TEST
  suspended_waiter = ids[1];
#endif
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
