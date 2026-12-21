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
#include "../../../testsuite/unitary_tests/apex-buffer-would-block-check.h"
#include "../../../testsuite/unitary_tests/apex-queue-handler-receive-check.h"
#include <arinc653/error.h>
#include <arinc653/event.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/queueing.h>
#include <arinc653/semaphore.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE reporter;
static QUEUING_PORT_ID_TYPE input_queue;

char *pok_buffers_names[] = {"handler-buffer"};
static BUFFER_ID_TYPE handler_buffer;

char *pok_arinc653_events_names[] = {"handler-event"};
static EVENT_ID_TYPE handler_event;

char *pok_arinc653_semaphores_names[] = {"handler-sem", "restart-sem",
                                         "queued-sem"};
static SEMAPHORE_ID_TYPE handler_sem;

#ifdef POK_APEX_WARM_RESTART_TEST
static SEMAPHORE_ID_TYPE restart_sem;
static PROCESS_ID_TYPE restart_waiter;
static volatile bool_t restart_waiter_entered;

static SEMAPHORE_ID_TYPE queued_sem;
static PROCESS_ID_TYPE queued_waiter;
static volatile bool_t queued_waiter_entered;

static void wait_ungranted_across_restart(void) {
  RETURN_CODE_TYPE rc;
  queued_waiter_entered = TRUE;
  WAIT_SEMAPHORE(queued_sem, INFINITE_TIME_VALUE, &rc);
  printf("[hm] pre-restart ungranted waiter returned unexpectedly\n");
  pok_shutdown();
}

static void wait_across_restart(void) {
  RETURN_CODE_TYPE rc;
  restart_waiter_entered = TRUE;
  WAIT_SEMAPHORE(restart_sem, INFINITE_TIME_VALUE, &rc);
  printf("[hm] pre-restart semaphore waiter returned unexpectedly\n");
  pok_shutdown();
}

static bool_t create_restart_semaphores(void) {
  SEMAPHORE_NAME_TYPE grant_name = "restart-sem", queued_name = "queued-sem";
  RETURN_CODE_TYPE rc;
  CREATE_SEMAPHORE(grant_name, 0, 1, FIFO, &restart_sem, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  CREATE_SEMAPHORE(queued_name, 0, 1, FIFO, &queued_sem, &rc);
  return rc == NO_ERROR;
}

static bool_t recreated_semaphore_delivers_once(SEMAPHORE_ID_TYPE id) {
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_SEMAPHORE(id, 0, &rc);
  return rc == NOT_AVAILABLE;
}
#endif

static bool_t semaphore_rejects_handler_wait(void) {
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(handler_sem, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  WAIT_SEMAPHORE(handler_sem, 1000000, &rc);
  if (rc != INVALID_MODE)
    return FALSE;
  SIGNAL_SEMAPHORE(handler_sem, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_SEMAPHORE(handler_sem, 1000000, &rc);
  return rc == NO_ERROR;
}

static bool_t event_rejects_handler_wait(void) {
  RETURN_CODE_TYPE rc;
  WAIT_EVENT(handler_event, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  WAIT_EVENT(handler_event, 1000000, &rc);
  if (rc != INVALID_MODE)
    return FALSE;
  SET_EVENT(handler_event, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_EVENT(handler_event, 1000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  RESET_EVENT(handler_event, &rc);
  return rc == NO_ERROR;
}

static void handler(void) {
  ERROR_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(1000000, &rc);
  if (rc != INVALID_MODE)
    return;
  TIMED_WAIT(0, &rc);
  if (rc != INVALID_MODE)
    return;
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_MODE)
    return;
  if (!semaphore_rejects_handler_wait())
    return;
  if (!event_rejects_handler_wait())
    return;
  if (!check_buffer_would_block(handler_buffer))
    return;
  GET_ERROR_STATUS(&status, &rc);
  if (rc != NO_ERROR)
    return;
  GET_ERROR_STATUS(&status, &rc);
  if (rc == NO_ACTION && status.ERROR_CODE == APPLICATION_ERROR &&
      status.FAILED_PROCESS_ID == reporter && status.FAILED_ADDRESS == 0 &&
      status.LENGTH == 3 && status.MESSAGE[0] == 'P' &&
      status.MESSAGE[1] == 'O' && status.MESSAGE[2] == 'K' &&
      apex_queue_handler_receive_check(input_queue)) {
    printf("[hm] application error attributed to worker\n");
#ifdef POK_APEX_WARM_RESTART_TEST
    SET_EVENT(handler_event, &rc);
    if (rc != NO_ERROR)
      return;
    SIGNAL_SEMAPHORE(handler_sem, &rc);
    if (rc != NO_ERROR)
      return;
    SIGNAL_SEMAPHORE(restart_sem, &rc);
    if (rc != NO_ERROR)
      return;
    WAIT_SEMAPHORE(restart_sem, 0, &rc);
    if (rc != NOT_AVAILABLE)
      return;
    PROCESS_STATUS_TYPE queued_status;
    GET_PROCESS_STATUS(queued_waiter, &queued_status, &rc);
    if (rc != NO_ERROR || queued_status.PROCESS_STATE != WAITING)
      return;
    SET_PARTITION_MODE(WARM_START, &rc);
    printf("[hm] warm restart returned unexpectedly\n");
#else
    pok_shutdown();
#endif
  }
  for (;;)
    asm volatile("nop");
}

static void report_error(void) {
  RETURN_CODE_TYPE rc;
  ERROR_STATUS_TYPE status;
#ifdef POK_APEX_WARM_RESTART_TEST
  SET_PARTITION_MODE(WARM_START, &rc);
  if (rc != INVALID_MODE)
    return;
  TIMED_WAIT(3000000, &rc);
  if (rc != NO_ERROR || !restart_waiter_entered || !queued_waiter_entered)
    return;
  PROCESS_STATUS_TYPE waiter_status;
  GET_PROCESS_STATUS(restart_waiter, &waiter_status, &rc);
  if (rc != NO_ERROR || waiter_status.PROCESS_STATE != WAITING)
    return;
  SUSPEND(restart_waiter, &rc);
  if (rc != NO_ERROR)
    return;
#endif
  /* Let the source partition run, without consuming its frame here. */
  QUEUING_PORT_STATUS_TYPE queue;
  do {
    GET_QUEUING_PORT_STATUS(input_queue, &queue, &rc);
    if (rc != NO_ERROR)
      return;
    if (queue.NB_MESSAGE == 1)
      break;
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      return;
  } while (TRUE);
  GET_ERROR_STATUS(&status, &rc);
  if (rc == INVALID_CONFIG && apex_application_report_checks()) {
    APEX_BYTE message[] = {'P', 'O', 'K'};
    RAISE_APPLICATION_ERROR(APPLICATION_ERROR, message, sizeof(message), &rc);
  }
  for (;;)
    asm volatile("nop");
}

int main(void) {
#ifdef POK_APEX_WARM_RESTART_TEST
  PARTITION_STATUS_TYPE partition;
  RETURN_CODE_TYPE init_rc;
  GET_PARTITION_STATUS(&partition, &init_rc);
  if (init_rc != NO_ERROR)
    return 1;
  if (partition.OPERATING_MODE == WARM_START &&
      partition.START_CONDITION == PARTITION_RESTART) {
    EVENT_NAME_TYPE event_name = "handler-event";
    CREATE_EVENT(event_name, &handler_event, &init_rc);
    if (init_rc != NO_ERROR)
      return 1;
    WAIT_EVENT(handler_event, 0, &init_rc);
    if (init_rc != NOT_AVAILABLE)
      return 1;
    SEMAPHORE_NAME_TYPE sem_name = "handler-sem";
    CREATE_SEMAPHORE(sem_name, 0, 1, FIFO, &handler_sem, &init_rc);
    if (init_rc != NO_ERROR)
      return 1;
    WAIT_SEMAPHORE(handler_sem, 0, &init_rc);
    if (init_rc != NOT_AVAILABLE)
      return 1;
    if (!create_restart_semaphores() ||
        !recreated_semaphore_delivers_once(restart_sem) ||
        !recreated_semaphore_delivers_once(queued_sem))
      return 1;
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
  QUEUING_PORT_NAME_TYPE name = "datain";
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &input_queue, &rc);
  if (rc != NO_ERROR)
    return 1;
  EVENT_NAME_TYPE event_name = "handler-event";
  CREATE_EVENT(event_name, &handler_event, &rc);
  if (rc != NO_ERROR)
    return 1;
  SEMAPHORE_NAME_TYPE sem_name = "handler-sem";
  CREATE_SEMAPHORE(sem_name, 0, 1, FIFO, &handler_sem, &rc);
  if (rc != NO_ERROR)
    return 1;
  BUFFER_NAME_TYPE buffer_name = "handler-buffer";
  CREATE_BUFFER(buffer_name, 1, 1, FIFO, &handler_buffer, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ACTION)
    return 1;
  CREATE_PROCESS(&attr, &reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(reporter, &rc);
  if (rc != NO_ERROR)
    return 1;
#ifdef POK_APEX_WARM_RESTART_TEST
  if (!create_restart_semaphores())
    return 1;
  attr.ENTRY_POINT = wait_across_restart;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 'w';
  CREATE_PROCESS(&attr, &restart_waiter, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(restart_waiter, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = wait_ungranted_across_restart;
  attr.NAME[0] = 'q';
  CREATE_PROCESS(&attr, &queued_waiter, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(queued_waiter, &rc);
  if (rc != NO_ERROR)
    return 1;
#endif
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
