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
#include <core/partition.h>
#include <core/thread.h>
#if defined(POK_FRAMED_DEADLINE_TEST) || defined(POK_FRAMED_CLEAR_GRANT_TEST)
#include <core/time.h>
#endif
#include <libc/stdio.h>
#ifdef POK_YAML_FRAMED_STARTUP
#include "../apex-startup.h"
#endif

static QUEUING_PORT_ID_TYPE id;

#if !defined(POK_FRAMED_WAITER_ORDER_TEST) &&                                  \
    !defined(POK_FRAMED_SENDER_ORDER_TEST)
static bool_t waiter_seen;
#endif
#if defined(POK_FRAMED_LIFECYCLE_TEST) ||                                      \
    defined(POK_FRAMED_STOP_GRANT_TEST) ||                                     \
    defined(POK_FRAMED_CLEAR_GRANT_TEST)
static PROCESS_ID_TYPE receiver;
#endif

static void check_status(MESSAGE_RANGE_TYPE count, WAITING_RANGE_TYPE waiters) {
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.PORT_DIRECTION == DESTINATION &&
                  status.MAX_MESSAGE_SIZE == 4 && status.MAX_NB_MESSAGE == 2 &&
                  status.NB_MESSAGE == count &&
                  status.WAITING_PROCESSES == waiters,
              "framed destination status");
}

#if defined(POK_FRAMED_SENDER_ORDER_TEST)
static void receive(void) {
  RETURN_CODE_TYPE rc;
  check_status(0, 0);
#ifdef POK_FRAMED_SENDER_PRIORITY_TEST
  const APEX_BYTE expected[] = {1, 2, 4, 3};
#else
  const APEX_BYTE expected[] = {1, 2, 3, 4};
#endif
  for (unsigned i = 0; i < sizeof(expected); ++i) {
    APEX_BYTE payload[4];
    MESSAGE_SIZE_TYPE length;
    RECEIVE_QUEUING_MESSAGE(id, -2, payload, &length, &rc);
    smoke_check(rc == NO_ERROR && length == 1 && payload[0] == expected[i],
                "receive framed sender order");
  }
  check_status(0, 0);
#ifdef POK_FRAMED_SENDER_PRIORITY_TEST
  printf("[local] APEX queue priority sender order verified\n");
#else
  printf("[local] APEX queue FIFO sender arrival order verified\n");
#endif
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}
#elif defined(POK_FRAMED_WAITER_ORDER_TEST)
static volatile bool_t first_received, second_received;
#ifdef POK_FRAMED_CLEAR_GRANT_TEST
#define GRANT_TIMEOUT_NS 150000000
static pok_time_t receive_started;
#endif

static void finish_waiter_order(void) {
  check_status(0, 0);
#ifdef POK_FRAMED_CLEAR_GRANT_TEST
  printf("[local] APEX queue clear preserved the assigned frame\n");
#elif defined(POK_FRAMED_STOP_GRANT_TEST)
  printf("[local] APEX queue STOP released the assigned frame\n");
#elif defined(POK_FRAMED_PRIORITY_TIE_TEST)
  printf("[local] APEX queue equal-priority receiver arrival order verified\n");
#elif defined(POK_FRAMED_RECEIVER_PRIORITY_TEST)
  printf("[local] APEX queue priority receiver order verified\n");
#else
  printf("[local] APEX queue FIFO receiver arrival order verified\n");
#endif
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void receive(void) {
  APEX_BYTE payload[4];
  MESSAGE_SIZE_TYPE length;
  RETURN_CODE_TYPE rc;
#ifdef POK_FRAMED_CLEAR_GRANT_TEST
  smoke_check(pok_time_gettick(&receive_started) == POK_ERRNO_OK,
              "record finite receive start");
  RECEIVE_QUEUING_MESSAGE(id, GRANT_TIMEOUT_NS, payload, &length, &rc);
#else
  RECEIVE_QUEUING_MESSAGE(id, INFINITE_TIME_VALUE, payload, &length, &rc);
#endif
#ifdef POK_FRAMED_STOP_GRANT_TEST
  smoke_check(FALSE, "stopped granted receiver must not return");
#endif
#if defined(POK_FRAMED_RECEIVER_PRIORITY_TEST) &&                              \
    !defined(POK_FRAMED_PRIORITY_TIE_TEST)
  smoke_check(rc == NO_ERROR && length == 3 && payload[0] == 42 &&
                  payload[1] == 43 && payload[2] == 44,
              "earlier lower-priority receiver gets the second frame");
#else
  smoke_check(rc == NO_ERROR && length == 2 && payload[0] == 23 &&
                  payload[1] == 24,
              "first arrival receives the first frame");
#endif
#ifdef POK_FRAMED_CLEAR_GRANT_TEST
  smoke_check(second_received, "clear runs before the assigned receiver");
#endif
  first_received = TRUE;
  if (second_received)
    finish_waiter_order();
  for (;;)
    pok_thread_sleep(1000000);
}

static void observe(void) {
  /* This worker has the lower thread ID but deliberately waits second. */
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  do {
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 0,
                "inspect the first queued receiver");
    if (status.WAITING_PROCESSES == 0)
      pok_thread_sleep(1000);
  } while (status.WAITING_PROCESSES == 0);
  check_status(0, 1);
#ifdef POK_FRAMED_CLEAR_GRANT_TEST
  SUSPEND(receiver, &rc);
  smoke_check(rc == NO_ERROR, "suspend receiver before assigning its grant");
#endif
  APEX_BYTE payload[4];
  MESSAGE_SIZE_TYPE length;
#if defined(POK_FRAMED_CLEAR_GRANT_TEST) || defined(POK_FRAMED_STOP_GRANT_TEST)
  /* Let the source publish, but remain the highest-priority runnable peer
   * when the destination's next window starts. */
  do {
    pok_thread_sleep(1000);
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR && !first_received,
                "inspect the reservation before its owner runs");
  } while (status.NB_MESSAGE == 0);
  smoke_check(status.NB_MESSAGE == 2, "both frames present before control");
  smoke_check(status.WAITING_PROCESSES == 0,
              "assigned receiver no longer counts as waiting");
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE && length == 0,
              "poll cannot take a reserved frame");
#ifdef POK_FRAMED_STOP_GRANT_TEST
  STOP(receiver, &rc);
  smoke_check(rc == NO_ERROR, "STOP succeeds after the frame is assigned");
  PROCESS_STATUS_TYPE stopped;
  GET_PROCESS_STATUS(receiver, &stopped, &rc);
  smoke_check(rc == NO_ERROR && stopped.PROCESS_STATE == DORMANT,
              "stopped grant owner becomes dormant");
  check_status(2, 0);
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NO_ERROR && length == 2 && payload[0] == 23 &&
                  payload[1] == 24,
              "STOP releases the first reserved frame");
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NO_ERROR && length == 3 && payload[0] == 42 &&
                  payload[1] == 43 && payload[2] == 44,
              "STOP preserves the following frame");
  finish_waiter_order();
#else
  pok_time_t now;
  smoke_check(pok_time_gettick(&now) == POK_ERRNO_OK &&
                  now - receive_started < GRANT_TIMEOUT_NS,
              "receive grant was assigned before its deadline");
  CLEAR_QUEUING_PORT(id, &rc);
  smoke_check(rc == NO_ERROR, "clear destination with assigned frame");
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  smoke_check(rc == NO_ERROR && status.NB_MESSAGE == 0,
              "clear discards all unassigned frames");
  smoke_check(status.WAITING_PROCESSES == 0,
              "cleared reservation remains excluded from the waiter count");
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE && length == 0,
              "poll after clear cannot take a reserved frame");
  /* Allow a clock tick between the worker's timestamp and syscall entry. */
  do {
    smoke_check(pok_thread_sleep(1000) == POK_ERRNO_OK &&
                    pok_time_gettick(&now) == POK_ERRNO_OK,
                "wait past the original receive deadline");
  } while (now - receive_started < GRANT_TIMEOUT_NS + 10000000);
  smoke_check(!first_received, "granted receiver stayed suspended");
  check_status(0, 0);
  second_received = TRUE;
  RESUME(receiver, &rc);
  smoke_check(rc == NO_ERROR, "resume granted receiver after deadline");
#endif
#else
  RECEIVE_QUEUING_MESSAGE(id, INFINITE_TIME_VALUE, payload, &length, &rc);
#if defined(POK_FRAMED_RECEIVER_PRIORITY_TEST) &&                              \
    !defined(POK_FRAMED_PRIORITY_TIE_TEST)
  smoke_check(rc == NO_ERROR && length == 2 && payload[0] == 23 &&
                  payload[1] == 24,
              "later higher-priority receiver gets the first frame");
#else
  smoke_check(rc == NO_ERROR && length == 3 && payload[0] == 42 &&
                  payload[1] == 43 && payload[2] == 44,
              "second arrival receives the second frame");
#endif
#endif
  second_received = TRUE;
  if (first_received)
    finish_waiter_order();
  for (;;)
    pok_thread_sleep(1000000);
}
#else
static void receive(void);

static void observe(void) {
#ifdef POK_FRAMED_RESTART_POPULATED
  QUEUING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  do {
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR && status.WAITING_PROCESSES == 0,
                "inspect frame before restart");
    if (status.NB_MESSAGE == 0)
      pok_thread_sleep(1000);
  } while (status.NB_MESSAGE == 0);
  check_status(2, 0);
#else
  check_status(0, 1);
  RETURN_CODE_TYPE clear_rc;
  CLEAR_QUEUING_PORT(id, &clear_rc);
  smoke_check(clear_rc == NO_ERROR, "clear empty destination with a waiter");
  check_status(0, 1);
#endif
#if defined(POK_FRAMED_RESTART_TEST)
#ifdef POK_FRAMED_RESTART_POPULATED
  printf("[local] APEX queue frame queued before cold restart\n");
#else
  printf("[local] APEX queue waiter parked before cold restart\n");
#endif
#ifndef POK_PEER_DATA
#define POK_PEER_DATA 0x2000c000u
#endif
  /* Same deliberate peer-memory fault as the schedule recovery fixture. */
  (void)*(volatile uint32_t *)POK_PEER_DATA;
  smoke_check(FALSE, "expected partition memory protection fault");
#elif defined(POK_FRAMED_STOP_TEST)
  RETURN_CODE_TYPE rc;
  STOP(receiver, &rc);
  smoke_check(rc == NO_ERROR, "STOP rejected a blocked framed APEX receiver");
  check_status(0, 0);
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(receiver, &status, &rc);
  smoke_check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
              "stopped framed receiver is not DORMANT");
  waiter_seen = TRUE;
  receive();
#elif defined(POK_FRAMED_SUSPEND_TEST)
  RETURN_CODE_TYPE rc;
#ifdef POK_FRAMED_PERIODIC_PEER_TEST
  SUSPEND(receiver, &rc);
  smoke_check(rc == INVALID_MODE, "SUSPEND of periodic framed receiver");
  RESUME(receiver, &rc);
  smoke_check(rc == INVALID_MODE, "RESUME of periodic framed receiver");
  check_status(0, 1);
#else
  RESUME(receiver, &rc);
  smoke_check(rc == NO_ACTION, "RESUME of unsuspended framed receiver");
  check_status(0, 1);
  SUSPEND(receiver, &rc);
  smoke_check(rc == NO_ERROR,
              "SUSPEND rejected a blocked framed APEX receiver");
  check_status(0, 1);
  smoke_check(pok_thread_sleep(8000) == POK_ERRNO_OK,
              "wait past the suspended receive deadline");
  check_status(0, 0);
  RESUME(receiver, &rc);
  smoke_check(rc == NO_ERROR, "resume expired framed receiver");
#endif
  waiter_seen = TRUE;
#ifdef POK_YAML_FRAMED_STARTUP
  for (;;)
    pok_thread_sleep(1000000);
#else
  pok_thread_wait_infinite();
#endif
#else
  waiter_seen = TRUE;
#ifdef POK_YAML_FRAMED_STARTUP
  for (;;)
    pok_thread_sleep(1000000);
#else
  pok_thread_wait_infinite();
#endif
#endif
}

static void check_receive_deadline_overflow(void) {
  APEX_BYTE data[4] = {23, 24, 42, 43};
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_QUEUING_MESSAGE(id, 0x7fffffffffffffffLL, data, &length, &rc);
  smoke_check(rc == INVALID_PARAM && length == -1 && data[0] == 23 &&
                  data[1] == 24 && data[2] == 42 && data[3] == 43,
              "framed receive rejects deadline overflow without copying");
}

static void receive(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length;
  APEX_BYTE payload[4];
  APEX_BYTE sample[2] = {23, 24};
  SEND_QUEUING_MESSAGE(id, sample, sizeof(sample), 0, &rc);
  smoke_check(rc == INVALID_MODE, "destination rejects send");
#ifdef POK_FRAMED_RESTART_POPULATED
  for (;;)
    pok_thread_sleep(1000000);
#endif
  check_status(0, 0);
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE && length == 0, "empty framed destination");
  check_receive_deadline_overflow();
  check_status(0, 0);
#if defined(POK_FRAMED_SUSPEND_TEST) && !defined(POK_FRAMED_PERIODIC_PEER_TEST)
  payload[0] = 91;
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 5000000, payload, &length, &rc);
  smoke_check(rc == TIMED_OUT && length == 0 && payload[0] == 91,
              "expired suspended receive returns timeout without copying");
#endif
#ifdef POK_FRAMED_RESTART_TEST
  RECEIVE_QUEUING_MESSAGE(id, INFINITE_TIME_VALUE, payload, &length, &rc);
  smoke_check(FALSE, "blocked pre-restart receiver returned");
#endif
#ifdef POK_FRAMED_DEADLINE_TEST
  pok_time_t before, after;
  smoke_check(pok_time_gettick(&before) == POK_ERRNO_OK && before >= 30000000 &&
                  before < 40000000,
              "park in first destination window");
  RECEIVE_QUEUING_MESSAGE(id, 25000000, payload, &length, &rc);
  smoke_check(pok_time_gettick(&after) == POK_ERRNO_OK &&
                  after >= before + 25000000,
              "receiver dispatched after its deadline");
  smoke_check(rc == NO_ERROR, "frame ready before deadline must be delivered");
  printf("[local] APEX queue grant survived receiver dispatch delay\n");
#else
  /* Above UINT32_MAX microseconds; the low 32 bits in ns are only 1. */
  RECEIVE_QUEUING_MESSAGE(id, 4294967296001LL, payload, &length, &rc);
#endif
  smoke_check(waiter_seen && rc == NO_ERROR && length == 2 &&
                  payload[0] == 23 && payload[1] == 24,
              "first framed receive wakes waiter");
  check_status(1, 0);
  check_receive_deadline_overflow();
  check_status(1, 0);
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NO_ERROR && length == 3 && payload[0] == 42 &&
                  payload[1] == 43 && payload[2] == 44,
              "second framed receive preserves FIFO and length");
  check_status(0, 0);
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 1000000, payload, &length, &rc);
  smoke_check(rc == TIMED_OUT && length == 0,
              "empty framed destination timed out");
  check_status(0, 0);
#ifdef POK_FRAMED_CLEAR_TEST
  QUEUING_PORT_STATUS_TYPE status;
  for (unsigned attempt = 0;; ++attempt) {
    GET_QUEUING_PORT_STATUS(id, &status, &rc);
    smoke_check(rc == NO_ERROR && attempt < 250, "wait for frame to clear");
    if (status.NB_MESSAGE == 1)
      break;
    pok_thread_sleep(1000);
  }
  CLEAR_QUEUING_PORT(id, &rc);
  smoke_check(rc == NO_ERROR, "clear populated destination");
  check_status(0, 0);
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE, "cleared frame is not deliverable");
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 1000000, payload, &length, &rc);
  smoke_check(rc == TIMED_OUT && length == 0,
              "receive can wait on a cleared destination");
#endif
#ifdef POK_FRAMED_PERIODIC_PEER_TEST
  printf("[local] APEX queue periodic receiver stayed queued\n");
#endif
  printf("[local] APEX queue status, waiter and FIFO verified\n");
#if defined(__powerpc__) || defined(__sparc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

#endif

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "datain";
  RETURN_CODE_TYPE rc;
#ifdef POK_FRAMED_RESTART_TEST
  PARTITION_STATUS_TYPE partition;
  GET_PARTITION_STATUS(&partition, &rc);
  if (rc == NO_ERROR && partition.START_CONDITION == HM_PARTITION_RESTART) {
    smoke_check(partition.OPERATING_MODE == COLD_START,
                "expected cold restart");
    QUEUING_PORT_ID_TYPE previous = -1;
    GET_QUEUING_PORT_ID(name, &previous, &rc);
    smoke_check(rc == NO_ERROR, "retained endpoint still has an ID");
    CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &id, &rc);
    smoke_check(rc == NO_ACTION && id == previous,
                "retained endpoint is not a new creation");
#ifdef POK_FRAMED_RESTART_POPULATED
    check_status(2, 0);
    APEX_BYTE payload[4];
    MESSAGE_SIZE_TYPE length;
    RECEIVE_QUEUING_MESSAGE(id, 10000000, payload, &length, &rc);
    smoke_check(rc == NO_ERROR && length == 2 && payload[0] == 23 &&
                    payload[1] == 24,
                "receive retained frame exactly once");
    RECEIVE_QUEUING_MESSAGE(id, 10000000, payload, &length, &rc);
    smoke_check(rc == NO_ERROR && length == 2 && payload[0] == 42 &&
                    payload[1] == 43,
                "receive second retained frame exactly once");
    check_status(0, 0);
    printf("[local] APEX queue restart retained endpoint and frame\n");
#else
    check_status(0, 0);
    APEX_BYTE init_data[4] = {23, 24, 42, 43};
    MESSAGE_SIZE_TYPE init_len = -1;
    RECEIVE_QUEUING_MESSAGE(id, 10000000, init_data, &init_len, &rc);
    smoke_check(rc == INVALID_MODE && init_len == 0 && init_data[0] == 23,
                "initialization rejects a timed receive that would block");
    printf("[local] APEX queue restart cleared waiter but retained endpoint\n");
#endif
    pok_shutdown();
    for (;;)
      ;
  }
  smoke_check(rc == NO_ERROR && partition.START_CONDITION == NORMAL_START,
              "expected initial partition startup");
#endif
#ifdef POK_FRAMED_RECEIVER_PRIORITY_TEST
  const QUEUING_DISCIPLINE_TYPE discipline = PRIORITY;
#else
  const QUEUING_DISCIPLINE_TYPE discipline = FIFO;
#endif
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, discipline, &id, &rc);
  smoke_check(rc == NO_ERROR, "create framed destination");
  CLEAR_QUEUING_PORT(-1, &rc);
  smoke_check(rc == INVALID_PARAM, "queue clear rejects invalid ID");
  QUEUING_PORT_ID_TYPE lookup = -1;
  QUEUING_PORT_NAME_TYPE peer_name = "dataout";
  GET_QUEUING_PORT_ID(peer_name, &lookup, &rc);
  smoke_check(rc == INVALID_CONFIG && lookup == -1,
              "queue lookup is partition-local");
  GET_QUEUING_PORT_ID(name, &lookup, &rc);
  smoke_check(rc == NO_ERROR && lookup == id,
              "lookup local framed destination");
#ifdef POK_YAML_FRAMED_STARTUP
#ifdef POK_FRAMED_SENDER_ORDER_TEST
  start_framed_worker(receive, "receiver", 42);
#elif defined(POK_FRAMED_WAITER_ORDER_TEST)
#ifdef POK_FRAMED_STOP_GRANT_TEST
  start_framed_worker(observe, "stopper", 42);
  receiver = start_framed_worker(receive, "first", 40);
#elif defined(POK_FRAMED_CLEAR_GRANT_TEST)
  start_framed_worker(observe, "clearer", 42);
  receiver = start_framed_worker(receive, "first", 40);
#elif defined(POK_FRAMED_RECEIVER_PRIORITY_TEST)
  start_framed_worker(observe, "second", 42);
#ifdef POK_FRAMED_PRIORITY_TIE_TEST
  start_framed_worker(receive, "first", 42);
#else
  start_framed_worker(receive, "first", 40);
#endif
#else
  start_framed_worker(observe, "second", 40);
  start_framed_worker(receive, "first", 42);
#endif
#else
#ifdef POK_FRAMED_PERIODIC_PEER_TEST
  receiver = start_framed_worker_with_period(receive, "receiver", 42, 40000000);
#elif defined(POK_FRAMED_LIFECYCLE_TEST)
  receiver = start_framed_worker(receive, "receiver", 42);
#else
  start_framed_worker(receive, "receiver", 42);
#endif
  start_framed_worker(observe, "observer", 40);
#endif
  SET_PARTITION_MODE(NORMAL, &rc);
  smoke_check(FALSE, "NORMAL transition returned");
#else
#ifdef POK_FRAMED_SENDER_ORDER_TEST
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = receive};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "receiver thread");
#else
#if defined(POK_FRAMED_LIFECYCLE_TEST) ||                                      \
    defined(POK_FRAMED_STOP_GRANT_TEST) ||                                     \
    defined(POK_FRAMED_CLEAR_GRANT_TEST)
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = receive,
#if defined(POK_FRAMED_STOP_GRANT_TEST) || defined(POK_FRAMED_CLEAR_GRANT_TEST)
      .BASE_PRIORITY = 40,
#else
      .BASE_PRIORITY = 42,
#endif
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "receiver",
  };
  CREATE_PROCESS(&process, &receiver, &rc);
  smoke_check(rc == NO_ERROR, "create APEX receiver");
  START(receiver, &rc);
  smoke_check(rc == NO_ERROR, "start APEX receiver");
  uint32_t tid;
#if defined(POK_FRAMED_STOP_GRANT_TEST) || defined(POK_FRAMED_CLEAR_GRANT_TEST)
  pok_thread_attr_t attr = {.priority = 42, .entry = observe};
#else
  pok_thread_attr_t attr = {.priority = 40, .entry = observe};
#endif
#elif defined(POK_FRAMED_WAITER_ORDER_TEST)
  /* Higher priority and lower ID must not let the second arrival overtake. */
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = observe};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "later receiver thread");
#ifdef POK_FRAMED_PRIORITY_TIE_TEST
  attr = (pok_thread_attr_t){.priority = 42, .entry = receive};
#else
  attr = (pok_thread_attr_t){.priority = 40, .entry = receive};
#endif
#else
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = receive};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "receiver thread");
  attr = (pok_thread_attr_t){.priority = 40, .entry = observe};
#endif
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "observer thread");
#endif
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
#endif
  return 0;
}
