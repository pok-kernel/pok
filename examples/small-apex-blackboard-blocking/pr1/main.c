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
#ifdef POK_APEX_BLACKBOARD_SUSPEND_TEST
#include <core/semaphore.h>
#include <middleware/blackboard.h>
#endif
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_blackboards_names[] = {"test", "spare"};
static BLACKBOARD_ID_TYPE id;
static PROCESS_ID_TYPE reader_id;
static volatile int ready_for_display;
#ifdef POK_APEX_BLACKBOARD_SUSPEND_TEST
extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];
static PROCESS_ID_TYPE second_reader_id;
static volatile unsigned resume_requested;
static volatile unsigned completed_reads;
static volatile uint32_t expected_read = 42;

static void read_grant(unsigned ordinal) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = -1;
  uint32_t value = 0;
  READ_BLACKBOARD(id, 100000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (resume_requested != ordinal || rc != NO_ERROR ||
      length != sizeof(value) || value != expected_read) {
    printf(
        "[blackboard] reader returned before its RESUME or with wrong data\n");
    pok_shutdown();
    for (;;)
      ;
  }
  ++completed_reads;
  STOP_SELF();
}

static void second_waiter(void) { read_grant(2); }

static bool_t check_copy_lock_waiter(void) {
  BLACKBOARD_STATUS_TYPE status;
  PROCESS_STATUS_TYPE reader;
  RETURN_CODE_TYPE rc;
  uint32_t value = 42;
  DISPLAY_BLACKBOARD(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  if (rc != NO_ERROR)
    return FALSE;
  const pok_sem_id_t copy_lock = pok_blackboards[id].copy_lock;
  if (pok_sem_trywait(copy_lock) != POK_ERRNO_OK)
    return FALSE;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.EMPTY_INDICATOR != OCCUPIED ||
      status.WAITING_PROCESSES != 0)
    return FALSE;
  completed_reads = 0;
  START(second_reader_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_PROCESS_STATUS(second_reader_id, &reader, &rc);
  if (rc != NO_ERROR || reader.PROCESS_STATE != WAITING || completed_reads)
    return FALSE;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.WAITING_PROCESSES != 1) {
    printf("[blackboard] copy-lock waiter missing from status\n");
    return FALSE;
  }
  if (pok_sem_signal_apex(copy_lock) != POK_ERRNO_OK)
    return FALSE;
  TIMED_WAIT(2000000, &rc);
  if (rc != NO_ERROR || completed_reads != 1)
    return FALSE;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.EMPTY_INDICATOR == OCCUPIED &&
         status.WAITING_PROCESSES == 0;
}

static bool_t empty_board_has_waiters(WAITING_RANGE_TYPE expected) {
  BLACKBOARD_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.EMPTY_INDICATOR == EMPTY &&
         status.WAITING_PROCESSES == expected;
}

static bool_t check_redisplay_grants(void) {
  const PROCESS_ID_TYPE readers[] = {reader_id, second_reader_id};
  RETURN_CODE_TYPE rc;
  BLACKBOARD_STATUS_TYPE queued;
  completed_reads = 0;
  resume_requested = 0;
  expected_read = 42;
  for (unsigned n = 0; n < 2; ++n) {
    START(readers[n], &rc);
    if (rc != NO_ERROR)
      return FALSE;
  }
  /* The first reader runs its existing 20 ms timeout check first. */
  TIMED_WAIT(25000000, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(2))
    return FALSE;
  for (unsigned n = 0; n < 2; ++n) {
    SUSPEND(readers[n], &rc);
    if (rc != NO_ERROR)
      return FALSE;
  }
  for (unsigned n = 0; n < 2; ++n) {
    uint32_t value = n == 0 ? 42 : 73;
    expected_read = value;
    DISPLAY_BLACKBOARD(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
    if (rc != NO_ERROR || completed_reads != n)
      return FALSE;
    GET_BLACKBOARD_STATUS(id, &queued, &rc);
    if (rc != NO_ERROR || queued.WAITING_PROCESSES != 0)
      return FALSE;
    CLEAR_BLACKBOARD(id, &rc);
    if (rc != NO_ERROR || !apex_blackboard_poll_is_empty(id))
      return FALSE;
    resume_requested = n + 1;
    RESUME(readers[n], &rc);
    if (rc != NO_ERROR)
      return FALSE;
    TIMED_WAIT(2000000, &rc);
    if (rc != NO_ERROR || completed_reads != n + 1)
      return FALSE;
  }
  expected_read = 42;
  return apex_blackboard_poll_is_empty(id);
}

static bool_t check_mixed_waiters(void) {
  RETURN_CODE_TYPE rc;
  CLEAR_BLACKBOARD(id, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(0))
    return FALSE;

  /* The first reader enters the event wait before we take the copy lock. */
  START(reader_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(1))
    return FALSE;

  const pok_sem_id_t copy_lock = pok_blackboards[id].copy_lock;
  if (pok_sem_trywait(copy_lock) != POK_ERRNO_OK)
    return FALSE;
  START(second_reader_id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(2))
    return FALSE;

  STOP(reader_id, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(1))
    return FALSE;
  STOP(second_reader_id, &rc);
  if (rc != NO_ERROR || !empty_board_has_waiters(0))
    return FALSE;
  return pok_sem_signal_apex(copy_lock) == POK_ERRNO_OK &&
         empty_board_has_waiters(0);
}
#endif

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = -1;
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
  READ_BLACKBOARD(id, 20000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  GET_TIME(&ended, &clock_rc);
  if (clock_rc != NO_ERROR || ended - started < 20000000) {
    printf("[blackboard] finite read returned before its deadline\n");
    pok_shutdown();
    for (;;)
      ;
  }
  if (rc != TIMED_OUT || length != 0 || value != 0) {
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
  read_grant(1);
#else
  if (apex_blackboard_read_matches(id, -2, 42))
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
  BLACKBOARD_NAME_TYPE spare = "spare";
  BLACKBOARD_ID_TYPE rejected = -1;
  CREATE_BLACKBOARD(spare, sizeof(uint32_t), &rejected, &rc);
  if (rc != INVALID_MODE || rejected != -1) {
    printf("[blackboard] creation in NORMAL not rejected\n");
    pok_shutdown();
    for (;;)
      ;
  }
  BLACKBOARD_STATUS_TYPE expiry_status;
  SUSPEND(reader_id, &rc);
  if (rc != NO_ERROR)
    goto expiry_failed;
  GET_BLACKBOARD_STATUS(id, &expiry_status, &rc);
  if (rc != NO_ERROR || expiry_status.WAITING_PROCESSES != 1)
    goto expiry_failed;
  TIMED_WAIT(25000000, &rc);
  if (rc != NO_ERROR)
    goto expiry_failed;
  GET_BLACKBOARD_STATUS(id, &expiry_status, &rc);
  if (rc != NO_ERROR || expiry_status.WAITING_PROCESSES != 0 ||
      ready_for_display)
    goto expiry_failed;
  RESUME(reader_id, &rc);
  if (rc != NO_ERROR)
    goto expiry_failed;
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
      BLACKBOARD_STATUS_TYPE queued;
      GET_BLACKBOARD_STATUS(id, &queued, &rc);
      if (rc != NO_ERROR || queued.WAITING_PROCESSES != 1 ||
          !apex_blackboard_check_empty_overflow(id))
        goto clear_failed;
      CLEAR_BLACKBOARD(1, &rc);
      if (rc != INVALID_PARAM)
        goto clear_failed;
      CLEAR_BLACKBOARD(id, &rc);
      if (rc != NO_ERROR)
        goto clear_failed;
      GET_PROCESS_STATUS(reader_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
        goto clear_failed;
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
      STOP(reader_id, &rc);
      if (rc != NO_ERROR) {
        printf("[blackboard] STOP rejected blocked reader\n");
        pok_shutdown();
        for (;;)
          ;
      }
#elif defined(POK_APEX_BLACKBOARD_SUSPEND_TEST)
      START(second_reader_id, &rc);
      if (rc != NO_ERROR)
        goto clear_failed;
      TIMED_WAIT(1000000, &rc);
      if (rc != NO_ERROR)
        goto clear_failed;
      GET_BLACKBOARD_STATUS(id, &queued, &rc);
      if (rc != NO_ERROR || queued.WAITING_PROCESSES != 2)
        goto clear_failed;
      SUSPEND(reader_id, &rc);
      if (rc != NO_ERROR)
        goto clear_failed;
      SUSPEND(second_reader_id, &rc);
      if (rc != NO_ERROR)
        goto clear_failed;
#endif
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
      GET_BLACKBOARD_STATUS(id, &queued, &rc);
      if (rc != NO_ERROR || queued.WAITING_PROCESSES != 0)
        goto clear_failed;
#endif
      uint32_t value = 42;
      DISPLAY_BLACKBOARD(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
#ifdef POK_APEX_BLACKBOARD_STOP_TEST
      if (rc == NO_ERROR) {
        TIMED_WAIT(2000000, &rc);
        if (rc == NO_ERROR) {
          GET_PROCESS_STATUS(reader_id, &status, &rc);
          if (rc == NO_ERROR && status.PROCESS_STATE == DORMANT &&
              apex_blackboard_read_matches(id, 0, 42) &&
              apex_blackboard_short_message(id))
            printf("[blackboard] stopped reader cancellation verified\n");
        }
      }
      pok_shutdown();
#elif defined(POK_APEX_BLACKBOARD_SUSPEND_TEST)
      if (rc != NO_ERROR || completed_reads != 0)
        goto clear_failed;
      GET_BLACKBOARD_STATUS(id, &queued, &rc);
      if (rc != NO_ERROR || queued.WAITING_PROCESSES != 0)
        goto clear_failed;
      CLEAR_BLACKBOARD(id, &rc);
      if (rc != NO_ERROR || !apex_blackboard_poll_is_empty(id))
        goto clear_failed;
      TIMED_WAIT(120000000, &rc);
      if (rc != NO_ERROR || completed_reads != 0)
        goto clear_failed;
      const PROCESS_ID_TYPE readers[] = {reader_id, second_reader_id};
      for (unsigned n = 0; n < 2; ++n) {
        GET_PROCESS_STATUS(readers[n], &status, &rc);
        if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
          goto clear_failed;
        resume_requested = n + 1;
        RESUME(readers[n], &rc);
        if (rc != NO_ERROR)
          goto clear_failed;
        TIMED_WAIT(2000000, &rc);
        if (rc != NO_ERROR || completed_reads != n + 1)
          goto clear_failed;
      }
      if (!apex_blackboard_poll_is_empty(id) || !check_redisplay_grants()) {
        printf("[blackboard] redisplay grant check failed\n");
        goto clear_failed;
      }
      if (!check_copy_lock_waiter())
        goto clear_failed;
      if (!check_mixed_waiters()) {
        printf("[blackboard] mixed waiter count check failed\n");
        goto clear_failed;
      }
      printf("[blackboard] suspended reader resumed with displayed value\n");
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
expiry_failed:
  printf("[blackboard] suspended reader expiry status check failed\n");
  pok_shutdown();
  for (;;)
    ;
clear_failed:
  printf("[blackboard] clear or waiter status check failed\n");
  pok_shutdown();
  for (;;)
    ;
}

int main(void) {
  BLACKBOARD_NAME_TYPE name = "test";
  RETURN_CODE_TYPE rc;
  BLACKBOARD_ID_TYPE rejected = -1;
  BLACKBOARD_NAME_TYPE unknown = "unknown";
  GET_BLACKBOARD_ID(unknown, &rejected, &rc);
  if (!(rc == INVALID_CONFIG && rejected == -1))
    return 1;
  GET_BLACKBOARD_ID(name, &rejected, &rc);
  if (!(rc == INVALID_CONFIG && rejected == -1))
    return 1;
  CREATE_BLACKBOARD(name, 0, &rejected, &rc);
  if (rc != INVALID_PARAM || rejected != -1)
    return 1;
  CREATE_BLACKBOARD(name, -1, &rejected, &rc);
  if (rc != INVALID_PARAM || rejected != -1)
    return 1;
  CREATE_BLACKBOARD(name, 1025, &rejected, &rc);
  if (rc != INVALID_CONFIG || rejected != -1)
    return 1;
  CREATE_BLACKBOARD(name, sizeof(uint32_t), &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  BLACKBOARD_NAME_TYPE spare = "spare";
  CREATE_BLACKBOARD(spare, 1021, &rejected, &rc);
  if (rc != INVALID_CONFIG || rejected != -1)
    return 1;
  BLACKBOARD_ID_TYPE found = -1;
  GET_BLACKBOARD_ID(name, &found, &rc);
  if (!(rc == NO_ERROR && found == id))
    return 1;
  BLACKBOARD_STATUS_TYPE status = {.EMPTY_INDICATOR = OCCUPIED,
                                   .MAX_MESSAGE_SIZE = 23,
                                   .WAITING_PROCESSES = 24};
  GET_BLACKBOARD_STATUS(1, &status, &rc);
  if (rc != INVALID_PARAM || status.EMPTY_INDICATOR != OCCUPIED ||
      status.MAX_MESSAGE_SIZE != 23 || status.WAITING_PROCESSES != 24)
    return 1;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.EMPTY_INDICATOR != EMPTY ||
      status.MAX_MESSAGE_SIZE != sizeof(uint32_t) ||
      status.WAITING_PROCESSES != 0)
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
#ifdef POK_APEX_BLACKBOARD_SUSPEND_TEST
  attr.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)second_waiter;
  attr.BASE_PRIORITY = 10;
  attr.NAME[0] = 'b';
  CREATE_PROCESS(&attr, &second_reader_id, &rc);
  if (rc != NO_ERROR)
    return 1;
#endif
  START(reader_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
