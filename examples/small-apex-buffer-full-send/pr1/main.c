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

char *pok_buffers_names[] = {"test"};
static BUFFER_ID_TYPE buffer;
static PROCESS_ID_TYPE sender_id;
static volatile int ready_for_drain;
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
static volatile int resume_requested;
#endif

static void finish(const char *result) {
  printf("[buffer] %s\n", result);
  pok_shutdown();
  for (;;)
    ;
}

static void send_value(uint32_t value, SYSTEM_TIME_TYPE timeout,
                       RETURN_CODE_TYPE *rc) {
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), timeout, rc);
}

static uint32_t receive_value(void) {
  uint32_t value = 0;
  MESSAGE_SIZE_TYPE length = 0;
  RETURN_CODE_TYPE rc;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != NO_ERROR || length != sizeof(value))
    finish("could not drain FIFO");
  return value;
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  SYSTEM_TIME_TYPE started, ended;
  send_value(11, 0, &rc);
  if (rc != NO_ERROR)
    finish("first send failed");
  send_value(22, 0, &rc);
  if (rc != NO_ERROR)
    finish("second send failed");
  GET_TIME(&started, &rc);
  if (rc != NO_ERROR)
    finish("initial clock read failed");
  send_value(99, 2000000, &rc);
  if (rc != TIMED_OUT)
    finish("full finite send did not time out");
  GET_TIME(&ended, &rc);
  if (rc != NO_ERROR || ended - started < 2000000)
    finish("finite send returned before its deadline");
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
  ready_for_drain = 1;
  send_value(99, 20000000, &rc);
  if (!resume_requested || rc != TIMED_OUT)
    finish("suspended finite sender did not time out after RESUME");
  ready_for_drain = 2;
#else
  ready_for_drain = 1;
#endif
  send_value(33, INFINITE_TIME_VALUE, &rc);
#ifdef POK_APEX_BUFFER_SENDER_STOP_TEST
  finish("stopped sender ran again");
#else
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
  if (!resume_requested)
    finish("suspended sender ran before RESUME");
#endif
  if (rc != NO_ERROR)
    finish("blocked sender did not receive a free slot");
  if (receive_value() != 22 || receive_value() != 33)
    finish("FIFO order changed after blocked send");
  uint32_t extra = 0;
  MESSAGE_SIZE_TYPE length = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&extra, &length, &rc);
  if (rc != NOT_AVAILABLE)
    finish("timed-out send left a message");
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
  finish("suspended sender resumed with its reservation");
#else
  finish("full-send timeout, wakeup, and FIFO verified");
#endif
#endif
}

static void check_sender_waiters(MESSAGE_RANGE_TYPE count) {
  BUFFER_STATUS_TYPE status = {.WAITING_PROCESSES = -1};
  RETURN_CODE_TYPE rc;
  GET_BUFFER_STATUS(buffer, &status, &rc);
  if (rc != NO_ERROR || status.WAITING_PROCESSES != count) {
    printf("[buffer] sender waiter count: expected %d, got %d (rc %d)\n",
           (int)count, (int)status.WAITING_PROCESSES, (int)rc);
    finish("buffer status reports the wrong sender waiter count");
  }
}

static void signaler(void) {
  RETURN_CODE_TYPE rc;
  for (int i = 0; i < 20; ++i) {
    TIMED_WAIT(1000000, &rc);
    if (rc != NO_ERROR)
      finish("drainer sleep failed");
    if (ready_for_drain) {
      PROCESS_STATUS_TYPE status;
      GET_PROCESS_STATUS(sender_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
        finish("sender was not waiting before drain");
      check_sender_waiters(1);
#ifdef POK_APEX_BUFFER_SUSPEND_TEST
      if (ready_for_drain == 1) {
        SUSPEND(sender_id, &rc);
        if (rc != NO_ERROR)
          finish("SUSPEND rejected finite sender");
        check_sender_waiters(1);
        TIMED_WAIT(30000000, &rc);
        if (rc != NO_ERROR || ready_for_drain != 1)
          finish("finite sender ran before RESUME");
        GET_PROCESS_STATUS(sender_id, &status, &rc);
        if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
          finish("expired sender did not stay suspended");
        check_sender_waiters(0);
        resume_requested = 1;
        RESUME(sender_id, &rc);
        if (rc != NO_ERROR)
          finish("RESUME rejected expired sender");
        TIMED_WAIT(1000000, &rc);
        if (rc != NO_ERROR || ready_for_drain != 2)
          finish("expired sender did not reach its next wait");
        resume_requested = 0;
        continue;
      }
#endif
#ifdef POK_APEX_BUFFER_SENDER_STOP_TEST
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      SUSPEND(sender_id, &rc);
      if (rc != NO_ERROR)
        finish("could not suspend buffer waiter before grant");
      check_sender_waiters(1);
#else
      STOP(sender_id, &rc);
      if (rc != NO_ERROR)
        finish("STOP rejected blocked sender");
      check_sender_waiters(0);
#endif
#elif defined(POK_APEX_BUFFER_SUSPEND_TEST)
      SUSPEND(sender_id, &rc);
      if (rc != NO_ERROR)
        finish("SUSPEND rejected blocked sender");
      check_sender_waiters(1);
#endif
      if (receive_value() != 11)
        finish("full FIFO lost its oldest message");
      check_sender_waiters(0);
#ifdef POK_APEX_BUFFER_SENDER_STOP_TEST
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      send_value(44, 0, &rc);
      if (rc != NOT_AVAILABLE)
        finish("later sender took a reserved slot");
      STOP(sender_id, &rc);
      if (rc != NO_ERROR)
        finish("STOP rejected granted sender");
      send_value(44, 0, &rc);
      if (rc != NO_ERROR || receive_value() != 22 || receive_value() != 44)
        finish("STOP lost a reserved slot");
      send_value(22, 0, &rc);
      if (rc != NO_ERROR)
        finish("could not restore queue for baseline checks");
#endif
      TIMED_WAIT(2000000, &rc);
      if (rc != NO_ERROR)
        finish("post-STOP wait failed");
      GET_PROCESS_STATUS(sender_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != DORMANT)
        finish("stopped sender did not stay dormant");
      if (receive_value() != 22)
        finish("queued FIFO data changed after STOP");
      uint32_t extra = 0;
      MESSAGE_SIZE_TYPE length = 0;
      RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&extra, &length, &rc);
      if (rc != NOT_AVAILABLE)
        finish("cancelled send added a message");
      send_value(44, 0, &rc);
      if (rc != NO_ERROR || receive_value() != 44)
        finish("cancelled sender leaked a slot");
#ifdef POK_APEX_BUFFER_STOP_GRANT_PROBE
      finish("stopped sender grant reclaimed");
#else
      finish("stopped sender cancellation verified");
#endif
#elif defined(POK_APEX_BUFFER_SUSPEND_TEST)
      TIMED_WAIT(2000000, &rc);
      if (rc != NO_ERROR)
        finish("wait before RESUME failed");
      GET_PROCESS_STATUS(sender_id, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING)
        finish("suspended sender did not stay waiting");
      resume_requested = 1;
      RESUME(sender_id, &rc);
      if (rc != NO_ERROR)
        finish("RESUME failed");
      TIMED_WAIT(1000000000, &rc);
#else
      TIMED_WAIT(1000000000, &rc);
#endif
      break;
    }
  }
  finish("drain did not wake sender");
}

int main(void) {
  BUFFER_NAME_TYPE name = "test";
  RETURN_CODE_TYPE rc;
  CREATE_BUFFER(name, sizeof(uint32_t), 2, FIFO, &buffer, &rc);
  if (rc != NO_ERROR)
    finish("buffer creation failed");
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
  CREATE_PROCESS(&attr, &sender_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)signaler;
  attr.BASE_PRIORITY = 9;
  attr.NAME[0] = 's';
  CREATE_PROCESS(&attr, &h, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(sender_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(h, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
