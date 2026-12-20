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

#ifdef POK_FRAMED_SENDER_TEST
static PROCESS_ID_TYPE sender_id;
static volatile bool_t entering_full_wait;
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
  APEX_BYTE first[4] = {23, 24};
  APEX_BYTE second[4] = {42, 43, 44};
  /* Give the receiver one window to block before producing messages. */
  pok_thread_sleep(40000);
  check_count(0);
  MESSAGE_SIZE_TYPE length;
  APEX_BYTE payload[4];
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  smoke_check(rc == INVALID_MODE, "source rejects receive");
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
  SEND_QUEUING_MESSAGE(id, first, 2, 0, &rc);
  smoke_check(rc == NOT_AVAILABLE, "full framed source");
  SEND_QUEUING_MESSAGE(id, first, 2, 1000000, &rc);
  smoke_check(rc == TIMED_OUT, "full framed source timed out");
  check_count(2);
  printf("[local] APEX queue full-send timeout verified\n");
#ifdef POK_FRAMED_SENDER_TEST
  entering_full_wait = TRUE;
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

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "dataout";
  RETURN_CODE_TYPE rc;
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &id, &rc);
  smoke_check(rc == NO_ERROR, "create framed source");
#ifdef POK_YAML_FRAMED_STARTUP
#ifdef POK_FRAMED_SENDER_TEST
  sender_id = start_framed_worker(send, "sender", 42);
  start_framed_worker(observe, "observer", 40);
#else
  start_framed_worker(send, "sender", 42);
#endif
  SET_PARTITION_MODE(NORMAL, &rc);
  smoke_check(FALSE, "NORMAL transition returned");
#else
#ifdef POK_FRAMED_SENDER_TEST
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
