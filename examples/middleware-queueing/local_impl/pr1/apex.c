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

#include "../../../local-middleware-smoke.h"
#include <arinc653/process.h>
#include <arinc653/queueing.h>
#ifdef POK_FRAMED_RESTART_POPULATED
#include "../apex-init-send-check.h"
#endif
#include <core/partition.h>
#include <core/thread.h>
#if defined(POK_FRAMED_DEADLINE_TEST) ||                                       \
    defined(POK_FRAMED_SENDER_GRANT_DEADLINE_TEST)
#include <core/time.h>
#endif
#include <libc/stdio.h>
#ifdef POK_YAML_FRAMED_STARTUP
#include "../apex-startup.h"
#endif

static QUEUING_PORT_ID_TYPE id;

#ifdef POK_FRAMED_SENDER_ORDER_TEST
#ifdef POK_FRAMED_SENDER_GRANT_DEADLINE_TEST
#define GRANT_TIMEOUT_NS 150000000
static PROCESS_ID_TYPE grant_sender;
static pok_time_t send_started;
static volatile bool_t send_completed;
#endif
static void send_byte(APEX_BYTE value, SYSTEM_TIME_TYPE timeout) {
  RETURN_CODE_TYPE rc;
  SEND_QUEUING_MESSAGE(id, &value, 1, timeout, &rc);
  smoke_check(rc == NO_ERROR, "sender order transfer");
}

static void send(void) {
  /* Use the second source window so the destination has already started. */
  pok_thread_sleep(40000);
  send_byte(1, 0);
  send_byte(2, 0);
#ifdef POK_FRAMED_SENDER_GRANT_DEADLINE_TEST
  smoke_check(pok_time_gettick(&send_started) == POK_ERRNO_OK,
              "record finite send start");
  send_byte(3, GRANT_TIMEOUT_NS);
  send_completed = TRUE;
#else
  /* Above UINT32_MAX microseconds; the low 32 bits in ns are only 1. */
  send_byte(3, 4294967296001LL);
#endif
  for (;;)
    pok_thread_sleep(1000000);
}

static void observe(void) {
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  do {
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR, "inspect the first queued sender");
    if (status.WAITING_PROCESSES == 0)
      pok_thread_sleep(1000);
  } while (status.WAITING_PROCESSES == 0);
  smoke_check(status.NB_MESSAGE == 2 && status.WAITING_PROCESSES == 1,
              "first sender parked on a full queue");
#ifdef POK_FRAMED_SENDER_GRANT_DEADLINE_TEST
  SUSPEND(grant_sender, &rc);
  smoke_check(rc == NO_ERROR, "suspend queued finite sender");
  do {
    smoke_check(pok_thread_sleep(1000) == POK_ERRNO_OK,
                "let receiver free a slot");
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR && !send_completed,
                "inspect source while sender is suspended");
  } while (status.WAITING_PROCESSES != 0);

  pok_time_t now;
  smoke_check(status.NB_MESSAGE < 2 && pok_time_gettick(&now) == POK_ERRNO_OK &&
                  now - send_started < GRANT_TIMEOUT_NS,
              "source slot assigned before deadline");
  APEX_BYTE value = 99;
  SEND_QUEUING_MESSAGE(id, &value, 1, 0, &rc);
  smoke_check(rc == NOT_AVAILABLE, "poll cannot take a reserved source slot");
  do {
    smoke_check(pok_thread_sleep(1000) == POK_ERRNO_OK &&
                    pok_time_gettick(&now) == POK_ERRNO_OK,
                "wait past original send deadline");
  } while (now - send_started < GRANT_TIMEOUT_NS + 10000000);
  smoke_check(!send_completed, "granted sender stayed suspended");
  SEND_QUEUING_MESSAGE(id, &value, 1, 0, &rc);
  smoke_check(rc == NOT_AVAILABLE, "reserved slot survived deadline");
  RESUME(grant_sender, &rc);
  smoke_check(rc == NO_ERROR, "resume granted sender past deadline");
  while (!send_completed)
    pok_thread_sleep(1000);
#endif
  send_byte(4, -2);
  for (;;)
    pok_thread_sleep(1000000);
}
#else
#ifdef POK_FRAMED_SENDER_TEST
static PROCESS_ID_TYPE sender_id;
static volatile bool_t entering_full_wait;
#ifdef POK_FRAMED_SENDER_SUSPEND_TEST
static volatile bool_t expired_send_returned;
#endif
static void observe(void) {
  while (!entering_full_wait)
    pok_thread_sleep(1000);
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_STATUS_TYPE status;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 1,
              "full framed source has sender");
#ifdef POK_FRAMED_SENDER_SUSPEND_TEST
  SUSPEND(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "SUSPEND rejected a blocked framed APEX sender");
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 1,
              "suspended sender stays queued");
  smoke_check(pok_thread_sleep(8000) == POK_ERRNO_OK,
              "wait past the suspended send deadline");
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 0 && !expired_send_returned,
              "expired suspended sender no longer counts as waiting");
  RESUME(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "resume expired framed sender");
  while (!expired_send_returned)
    pok_thread_sleep(1000);
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 1,
              "sender queued a fresh wait after its timeout");
  SUSPEND(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "suspend the fresh framed send");
  RESUME(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "resume framed sender");
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 1,
              "resumed sender still awaits space");
  STOP(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "stop resumed sender");
#else
  STOP(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "STOP rejected a blocked framed APEX sender");
#endif
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 2 &&
                  status.WAITING_PROCESSES == 0,
              "STOP removes only the queued sender");
  PROCESS_STATUS_TYPE process_status;
  GET_PROCESS_STATUS(sender_id, &process_status, &rc);
  smoke_check(rc == NO_ERROR && process_status.PROCESS_STATE == DORMANT,
              "stopped framed sender becomes DORMANT");
#ifdef POK_YAML_FRAMED_STARTUP
  printf("[local] APEX queue sender lifecycle verified\n");
  for (;;)
    pok_thread_sleep(1000000);
#else
  pok_thread_wait_infinite();
#endif
}

#endif

static void check_count(MESSAGE_RANGE_TYPE count) {
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.PORT_DIRECTION == SOURCE &&
                  status.MAX_MESSAGE_SIZE == 4 && status.MAX_NB_MESSAGE == 2 &&
                  status.NB_MESSAGE == count && status.WAITING_PROCESSES == 0,
              "framed source status");
}

static void send(void) {
#ifdef POK_FRAMED_RESTART_TEST
  for (;;)
    pok_thread_sleep(1000000);
#endif
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_NAME_TYPE name = "dataout";
  QUEUING_PORT_ID_TYPE late = -1;
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &late, &rc);
  smoke_check(rc == INVALID_MODE && late == -1, "queue creation in NORMAL");
  APEX_BYTE first[4] = {23, 24};
  APEX_BYTE second[4] = {42, 43, 44};
  /* Give the receiver one window to block before producing messages. */
#if defined(POK_FRAMED_SENDER_SUSPEND_TEST) && !defined(POK_YAML_FRAMED_STARTUP)
  pok_thread_sleep(75000);
#else
  pok_thread_sleep(40000);
#endif
  check_count(0);
  MESSAGE_SIZE_TYPE length;
  APEX_BYTE payload[4];
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == INVALID_MODE, "source rejects receive");
  APEX_BYTE oversized[5] = {0};
  SEND_QUEUING_MESSAGE(id, oversized, sizeof(oversized), 0, &rc);
  smoke_check(rc == INVALID_CONFIG, "oversized framed send");
  SEND_QUEUING_MESSAGE(id, oversized, 0, 0, &rc);
  smoke_check(rc == INVALID_PARAM, "zero-length framed send");
  SEND_QUEUING_MESSAGE(id, first, 2, 0x7fffffffffffffffLL, &rc);
  smoke_check(rc == INVALID_PARAM, "framed send rejects deadline overflow");
  check_count(0);
#ifdef POK_FRAMED_DEADLINE_TEST
  pok_time_t published;
#endif
  SEND_QUEUING_MESSAGE(id, first, 2, 0, &rc);
  smoke_check(rc == NO_ERROR, "first framed send");
#ifdef POK_FRAMED_DEADLINE_TEST
  smoke_check(pok_time_gettick(&published) == POK_ERRNO_OK &&
                  published >= 40000000 && published < 55000000,
              "publish frame before receive deadline");
  printf("[local] APEX queue published before receive deadline\n");
#endif
  check_count(1);
  SEND_QUEUING_MESSAGE(id, second, 3, 0, &rc);
  smoke_check(rc == NO_ERROR, "second framed send");
  check_count(2);
  SEND_QUEUING_MESSAGE(id, first, 2, 0x7fffffffffffffffLL, &rc);
  smoke_check(rc == INVALID_PARAM,
              "full framed source rejects deadline overflow");
  check_count(2);
  SEND_QUEUING_MESSAGE(id, first, 2, 0, &rc);
  smoke_check(rc == NOT_AVAILABLE, "full framed source");
  SEND_QUEUING_MESSAGE(id, first, 2, 1000000, &rc);
  smoke_check(rc == TIMED_OUT, "full framed source timed out");
  check_count(2);
  printf("[local] APEX queue full-send timeout verified\n");
#ifdef POK_FRAMED_CLEAR_TEST
  /* Let the receiver finish validating the original two frames first. */
  pok_thread_sleep(100000);
  SEND_QUEUING_MESSAGE(id, first, 2, 0, &rc);
  smoke_check(rc == NO_ERROR, "enqueue frame for queue clear");
#endif
#ifdef POK_FRAMED_SENDER_TEST
  entering_full_wait = TRUE;
#ifdef POK_FRAMED_SENDER_SUSPEND_TEST
  SEND_QUEUING_MESSAGE(id, first, 2, 5000000, &rc);
  smoke_check(rc == TIMED_OUT, "expired suspended framed send timed out");
  expired_send_returned = TRUE;
#endif
  SEND_QUEUING_MESSAGE(id, first, 2, 1000000000, &rc);
  smoke_check(FALSE, "blocked probe sender returned");
#endif
#ifdef POK_YAML_FRAMED_STARTUP
  for (;;)
    pok_thread_sleep(1000000);
#else
  pok_thread_wait_infinite();
#endif
}

#endif

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "dataout";
  RETURN_CODE_TYPE rc;
  /* Both deployments reserve the first source ID before creation. */
#ifdef POK_YAML_FRAMED_STARTUP
  const QUEUING_PORT_ID_TYPE unopened = 1;
#else
  const QUEUING_PORT_ID_TYPE unopened = 0;
#endif
  APEX_BYTE probe[4] = {23, 24, 42, 43};
  MESSAGE_SIZE_TYPE probe_length = -1;
  QUEUING_PORT_STATUS_TYPE probe_status = {.NB_MESSAGE = 7};
  SEND_QUEUING_MESSAGE(unopened, probe, 1, 0, &rc);
  smoke_check(rc == INVALID_PARAM, "reject send to unopened queue");
  RECEIVE_QUEUING_MESSAGE(unopened, 0, probe, &probe_length, &rc);
  smoke_check(rc == INVALID_PARAM && probe_length == -1 && probe[0] == 23,
              "reject receive from unopened queue without output changes");
  GET_QUEUING_PORT_STATUS(unopened, &probe_status, &rc);
  smoke_check(rc == INVALID_PARAM && probe_status.NB_MESSAGE == 7,
              "reject unopened queue status without output changes");
  CLEAR_QUEUING_PORT(unopened, &rc);
  smoke_check(rc == INVALID_PARAM, "reject clear on unopened queue");
  QUEUING_PORT_ID_TYPE candidate = -1;
  GET_QUEUING_PORT_ID(name, &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "lookup uncreated framed source");
  CREATE_QUEUING_PORT(name, 4, 2, (PORT_DIRECTION_TYPE)2, FIFO, &candidate,
                      &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "reject invalid queue direction");
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, (QUEUING_DISCIPLINE_TYPE)2,
                      &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "reject invalid queue discipline");
  CREATE_QUEUING_PORT(name, 3, 2, SOURCE, FIFO, &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "reject wrong configured queue message size");
  CREATE_QUEUING_PORT(name, 4, 1, SOURCE, FIFO, &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "reject wrong configured queue depth");
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "reject direction that disagrees with configuration");
  GET_QUEUING_PORT_ID(name, &candidate, &rc);
  smoke_check(rc == INVALID_CONFIG && candidate == -1,
              "mismatched creation did not open the queue");
#ifdef POK_FRAMED_SENDER_PRIORITY_TEST
  const QUEUING_DISCIPLINE_TYPE discipline = PRIORITY;
#else
  const QUEUING_DISCIPLINE_TYPE discipline = FIFO;
#endif
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, discipline, &id, &rc);
  smoke_check(rc == NO_ERROR, "create framed source");
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, discipline, &candidate, &rc);
  smoke_check(rc == NO_ACTION && candidate == id, "duplicate queue creation");
  CLEAR_QUEUING_PORT(id, &rc);
  smoke_check(rc == INVALID_MODE, "source rejects queue clear");
#ifdef POK_FRAMED_RESTART_POPULATED
  smoke_check(apex_init_send_check(id), "timed sends in initialization");
#endif
#ifdef POK_YAML_FRAMED_STARTUP
#ifdef POK_FRAMED_SENDER_ORDER_TEST
  start_framed_worker(observe, "second", 42);
#ifdef POK_FRAMED_SENDER_GRANT_DEADLINE_TEST
  grant_sender = start_framed_worker(send, "first", 40);
#else
  start_framed_worker(send, "first", 40);
#endif
#elif defined(POK_FRAMED_SENDER_TEST)
  sender_id = start_framed_worker(send, "sender", 42);
  start_framed_worker(observe, "observer", 40);
#else
  start_framed_worker(send, "sender", 42);
#endif
  SET_PARTITION_MODE(NORMAL, &rc);
  smoke_check(FALSE, "NORMAL transition returned");
#else
#ifdef POK_FRAMED_SENDER_ORDER_TEST
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = observe};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "later sender thread");
#ifdef POK_FRAMED_SENDER_GRANT_DEADLINE_TEST
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = send,
      .BASE_PRIORITY = 40,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "first",
  };
  CREATE_PROCESS(&process, &grant_sender, &rc);
  smoke_check(rc == NO_ERROR, "create sender grant owner");
  START(grant_sender, &rc);
  smoke_check(rc == NO_ERROR, "start sender grant owner");
#else
  attr = (pok_thread_attr_t){.priority = 40, .entry = send};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "first sender thread");
#endif
#elif defined(POK_FRAMED_SENDER_TEST)
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = send,
      .BASE_PRIORITY = 42,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "sender",
  };
  CREATE_PROCESS(&process, &sender_id, &rc);
  smoke_check(rc == NO_ERROR, "create APEX sender");
  START(sender_id, &rc);
  smoke_check(rc == NO_ERROR, "start APEX sender");
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 40, .entry = observe};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "observer thread");
#else
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = send};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK, "sender thread");
#endif
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
#endif
  return 0;
}
