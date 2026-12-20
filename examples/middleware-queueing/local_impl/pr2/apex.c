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
#ifdef POK_FRAMED_DEADLINE_TEST
#include <core/time.h>
#endif
#include <libc/stdio.h>
#ifdef POK_YAML_FRAMED_STARTUP
#include "../apex-startup.h"
#endif

static QUEUING_PORT_ID_TYPE id;

static bool_t waiter_seen;
#ifdef POK_FRAMED_LIFECYCLE_TEST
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

static void receive(void);

static void observe(void) {
  check_status(0, 1);
#if defined(POK_FRAMED_RESTART_TEST)
  printf("[local] APEX queue waiter parked before cold restart\n");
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
  SUSPEND(receiver, &rc);
  smoke_check(rc == NO_ERROR,
              "SUSPEND rejected a blocked framed APEX receiver");
  check_status(0, 1);
  RESUME(receiver, &rc);
  smoke_check(rc == NO_ERROR, "resume framed receiver");
  check_status(0, 1);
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

static void receive(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length;
  APEX_BYTE payload[4];
  APEX_BYTE sample[2] = {23, 24};
  SEND_QUEUING_MESSAGE(id, sample, sizeof(sample), 0, &rc);
  smoke_check(rc == INVALID_MODE, "destination rejects send");
  check_status(0, 0);
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE, "empty framed destination");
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
  RECEIVE_QUEUING_MESSAGE(id, 1000000000, payload, &length, &rc);
#endif
  smoke_check(waiter_seen && rc == NO_ERROR && length == 2 &&
                  payload[0] == 23 && payload[1] == 24,
              "first framed receive wakes waiter");
  check_status(1, 0);
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == NO_ERROR && length == 3 && payload[0] == 42 &&
                  payload[1] == 43 && payload[2] == 44,
              "second framed receive preserves FIFO and length");
  check_status(0, 0);
  RECEIVE_QUEUING_MESSAGE(id, 1000000, payload, &length, &rc);
  smoke_check(rc == TIMED_OUT, "empty framed destination timed out");
  check_status(0, 0);
  printf("[local] APEX queue status, waiter and FIFO verified\n");
#if defined(__powerpc__) || defined(__sparc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "datain";
  RETURN_CODE_TYPE rc;
#ifdef POK_FRAMED_RESTART_TEST
  PARTITION_STATUS_TYPE partition;
  GET_PARTITION_STATUS(&partition, &rc);
  if (rc == NO_ERROR && partition.START_CONDITION == HM_PARTITION_RESTART) {
    smoke_check(partition.OPERATING_MODE == COLD_START,
                "expected cold restart");
    QUEUING_PORT_ID_TYPE unopened = -1;
    GET_QUEUING_PORT_ID(name, &unopened, &rc);
    smoke_check(rc == INVALID_MODE && unopened == -1,
                "old endpoint survived restart");
    CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &id, &rc);
    smoke_check(rc == NO_ERROR, "recreate framed destination after restart");
    check_status(0, 0);
    printf("[local] APEX queue restart cleared waiter and endpoint\n");
    pok_shutdown();
    for (;;)
      ;
  }
  smoke_check(rc == NO_ERROR && partition.START_CONDITION == NORMAL_START,
              "expected initial partition startup");
#endif
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &id, &rc);
  smoke_check(rc == NO_ERROR, "create framed destination");
  QUEUING_PORT_ID_TYPE lookup = -1;
  QUEUING_PORT_NAME_TYPE peer_name = "dataout";
  GET_QUEUING_PORT_ID(peer_name, &lookup, &rc);
  smoke_check(rc == INVALID_CONFIG && lookup == -1,
              "queue lookup is partition-local");
  GET_QUEUING_PORT_ID(name, &lookup, &rc);
  smoke_check(rc == NO_ERROR && lookup == id,
              "lookup local framed destination");
#ifdef POK_YAML_FRAMED_STARTUP
#ifdef POK_FRAMED_LIFECYCLE_TEST
  receiver = start_framed_worker(receive, "receiver", 42);
#else
  start_framed_worker(receive, "receiver", 42);
#endif
  start_framed_worker(observe, "observer", 40);
  SET_PARTITION_MODE(NORMAL, &rc);
  smoke_check(FALSE, "NORMAL transition returned");
#else
#ifdef POK_FRAMED_LIFECYCLE_TEST
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = receive,
      .BASE_PRIORITY = 42,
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
  pok_thread_attr_t attr = {.priority = 40, .entry = observe};
#else
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = receive};
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "receiver thread");
  attr = (pok_thread_attr_t){.priority = 40, .entry = observe};
#endif
  smoke_check(pok_thread_create(&tid, &attr) == POK_ERRNO_OK,
              "observer thread");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
#endif
  return 0;
}
