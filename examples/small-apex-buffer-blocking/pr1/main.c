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

#include <arinc653/buffer.h>
#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_buffers_names[] = {"test", "late"};
static BUFFER_ID_TYPE buffer;
static PROCESS_ID_TYPE reader_id;
static volatile int ready_for_send;
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
static volatile int resume_requested;
#endif

static void finish(const char *result) {
  printf("[buffer] %s\n", result);
  pok_shutdown();
  for (;;)
    ;
}

static void waiter(void) {
  RETURN_CODE_TYPE rc, clock_rc;
  SYSTEM_TIME_TYPE started, ended;
  APEX_BYTE value[4] = {0, 0, 99, 99};
  MESSAGE_SIZE_TYPE length = 0;
  GET_TIME(&started, &clock_rc);
  if (clock_rc != NO_ERROR)
    finish("initial clock read failed");
  RECEIVE_BUFFER(buffer, 2000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != TIMED_OUT) {
    printf("[buffer] empty finite receive returned %d, expected TIMED_OUT\n",
           rc);
    pok_shutdown();
    for (;;)
      ;
  }
  GET_TIME(&ended, &clock_rc);
  if (clock_rc != NO_ERROR || ended - started < 2000000)
    finish("finite receive returned before its deadline");
  ready_for_send = 1;
  RECEIVE_BUFFER(buffer, 4294967296001LL, value, &length, &rc);
#ifdef POK_APEX_BUFFER_STOP_TEST
  finish("stopped receiver ran again");
#else
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
  if (!resume_requested)
    finish("suspended receiver ran before RESUME");
#endif
  if (rc != NO_ERROR || length != 2 || value[0] != 42 || value[1] != 43 ||
      value[2] != 99)
    finish("blocked receive did not return the sent value");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != NOT_AVAILABLE)
    finish("received value was not consumed");
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
  finish("suspended receiver resumed with its reservation");
#else
  finish("timeout and blocking receive wakeup verified");
#endif
#endif
}

static void signaler(void) {
  RETURN_CODE_TYPE rc;
  BUFFER_NAME_TYPE late = "late";
  BUFFER_ID_TYPE rejected = -1;
  CREATE_BUFFER(late, 4, 2, FIFO, &rejected, &rc);
  if (rc != INVALID_MODE || rejected != -1)
    finish("new buffer created in NORMAL");
  for (int i = 0; i < 20; ++i) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      finish("sender sleep failed");
    if (ready_for_send) {
      PROCESS_STATUS_TYPE status;
      GET_PROCESS_STATUS(reader_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
        finish("reader was not waiting before send");
      BUFFER_STATUS_TYPE buffer_status;
      GET_BUFFER_STATUS(buffer, &buffer_status, &rc);
      if (rc != NO_ERROR || buffer_status.WAITING_PROCESSES != 1)
        finish("waiting reader missing from buffer status");
#ifdef POK_APEX_BUFFER_STOP_TEST
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      SUSPEND(reader_id, &rc);
      if (rc != NO_ERROR)
        finish("could not suspend buffer waiter before grant");
#else
      STOP(reader_id, &rc);
      if (rc != NO_ERROR)
        finish("STOP rejected blocked receiver");
#endif
#elif defined(POK_APEX_BUFFER_SUSPEND_TEST)
      SUSPEND(reader_id, &rc);
      if (rc != NO_ERROR)
        finish("SUSPEND rejected blocked receiver");
#endif
      APEX_BYTE value[] = {42, 43};
      SEND_BUFFER(buffer, value, sizeof(value), 0x7fffffffffffffffLL, &rc);
      if (rc != INVALID_PARAM)
        finish("overflowing send timeout was accepted");
      SEND_BUFFER(buffer, value, sizeof(value), 0, &rc);
      if (rc != NO_ERROR)
        finish("send failed");
      GET_BUFFER_STATUS(buffer, &buffer_status, &rc);
      if (rc != NO_ERROR || buffer_status.WAITING_PROCESSES != 0)
        finish("granted or stopped reader counted as queued");
#ifdef POK_APEX_BUFFER_STOP_TEST
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      APEX_BYTE probe[4] = {99};
      MESSAGE_SIZE_TYPE probe_length = -1;
      RECEIVE_BUFFER(buffer, 0, probe, &probe_length, &rc);
      if (rc != NOT_AVAILABLE || probe[0] != 99 || probe_length != 0)
        finish("later receiver took a reserved message");
      STOP(reader_id, &rc);
      if (rc != NO_ERROR)
        finish("STOP rejected granted receiver");
#endif
      TIMED_WAIT(2000000, &rc);
      if (rc != NO_ERROR)
        finish("post-STOP wait failed");
      GET_PROCESS_STATUS(reader_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != DORMANT)
        finish("stopped receiver did not stay dormant");
      MESSAGE_SIZE_TYPE length = 0;
      APEX_BYTE received[4] = {0, 0, 99, 99};
      length = 99;
      RECEIVE_BUFFER(buffer, 0x7fffffffffffffffLL, received, &length, &rc);
      if (rc != INVALID_PARAM || length != 99 || received[0] != 0)
        finish("overflowing receive timeout changed the outputs");
      RECEIVE_BUFFER(buffer, 0, received, &length, &rc);
      if (rc != NO_ERROR || length != sizeof(value) || received[0] != 42 ||
          received[1] != 43 || received[2] != 99)
        finish("stopped receiver consumed the next message");
      RECEIVE_BUFFER(buffer, 0, received, &length, &rc);
      if (rc != NOT_AVAILABLE)
        finish("cancelled receive left an extra message");
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      finish("stopped receiver grant reclaimed");
#else
      finish("stopped receiver cancellation verified");
#endif
#elif defined(POK_APEX_BUFFER_SUSPEND_TEST)
      TIMED_WAIT(2000000, &rc);
      if (rc != NO_ERROR)
        finish("wait before RESUME failed");
      GET_PROCESS_STATUS(reader_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
        finish("suspended receiver did not stay waiting");
      resume_requested = 1;
      RESUME(reader_id, &rc);
      if (rc != NO_ERROR)
        finish("RESUME failed");
      TIMED_WAIT(1000000000, &rc);
#else
      TIMED_WAIT(1000000000, &rc);
#endif
      break;
    }
  }
  finish("sender did not wake reader");
}

int main(void) {
  BUFFER_NAME_TYPE name = "test";
  RETURN_CODE_TYPE rc;
  BUFFER_ID_TYPE rejected = -1;
  CREATE_BUFFER(name, 0, 2, FIFO, &rejected, &rc);
  if (!(rc == INVALID_PARAM && rejected == -1))
    finish("invalid buffer dimensions changed output");
  CREATE_BUFFER(name, 1, SYSTEM_LIMIT_NUMBER_OF_MESSAGES + 1, FIFO, &rejected,
                &rc);
  if (!(rc == INVALID_PARAM && rejected == -1))
    finish("invalid buffer dimensions changed output");
  CREATE_BUFFER(name, 1024, 2, FIFO, &rejected, &rc);
  if (!(rc == INVALID_CONFIG && rejected == -1))
    finish("buffer storage exhaustion changed output");
  CREATE_BUFFER(name, sizeof(uint32_t), 2, FIFO, &buffer, &rc);
  if (rc != NO_ERROR)
    finish("buffer creation failed");
  BUFFER_STATUS_TYPE status;
  GET_BUFFER_STATUS(buffer, &status, &rc);
  if (rc != NO_ERROR || status.NB_MESSAGE != 0 || status.MAX_NB_MESSAGE != 2 ||
      status.MAX_MESSAGE_SIZE != sizeof(uint32_t))
    finish("initial buffer status differs");
  APEX_BYTE marker = 42, data[sizeof(uint32_t)] = {0};
  SEND_BUFFER(buffer, &marker, sizeof(marker), 0, &rc);
  if (rc != NO_ERROR)
    finish("status fixture send failed");
  GET_BUFFER_STATUS(buffer, &status, &rc);
  if (rc != NO_ERROR || status.NB_MESSAGE != 1)
    finish("nonempty buffer status differs");
  MESSAGE_SIZE_TYPE length;
  RECEIVE_BUFFER(buffer, 0, data, &length, &rc);
  if (rc != NO_ERROR || length != sizeof(marker) || data[0] != marker)
    finish("status fixture drain failed");
  BUFFER_NAME_TYPE late = "late";
  CREATE_BUFFER(late, 1024, 1, FIFO, &rejected, &rc);
  if (rc != INVALID_CONFIG || rejected != -1)
    finish("aggregate buffer exhaustion changed output");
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
  START(reader_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
