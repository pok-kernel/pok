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
#include <arinc653/process.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_buffers_names[] = {"test"};
static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static BUFFER_ID_TYPE buffer;
static PROCESS_ID_TYPE peer, send_stop_peer, send_suspend_peer;
static volatile bool_t waiting, ran;

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length;
  uint32_t value;
  waiting = TRUE;
  RECEIVE_BUFFER(buffer, 100000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 42,
        "buffer waiter did not get expected value");
  ran = TRUE;
  STOP_SELF();
}

static void sender(void) {
  RETURN_CODE_TYPE rc;
  uint32_t value = 99;
  waiting = TRUE;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 100000000, &rc);
  check(rc == NO_ERROR, "blocked sender did not complete successfully");
  ran = TRUE;
  STOP_SELF();
}

static void check_sender_stop(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  PROCESS_ID_TYPE sender = send_stop_peer;
  waiting = FALSE;
  ran = FALSE;
  for (uint32_t value = 1; value <= 2; value++) {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "prefill buffer");
  }
  uint32_t extra = 3;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&extra, sizeof(extra), 0, &rc);
  check(rc == NOT_AVAILABLE, "buffer is not full before starting sender");
  START(sender, &rc);
  check(rc == NO_ERROR, "start sender");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow sender to block");
  GET_PROCESS_STATUS(sender, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the full buffer");
  STOP(sender, &rc);
  check(rc == NO_ERROR, "STOP rejected a blocked APEX buffer sender");
  uint32_t value = 0;
  MESSAGE_SIZE_TYPE length = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 1 && !ran,
        "freeing one buffer slot reordered data or dispatched the sender");
  GET_PROCESS_STATUS(sender, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped sender did not remain dormant");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 2,
        "second buffered value changed");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && !ran, "stopped sender enqueued a message");
}

static void check_sender_suspend(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  PROCESS_ID_TYPE sender = send_suspend_peer;
  waiting = FALSE;
  ran = FALSE;
  for (uint32_t value = 1; value <= 2; value++) {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "prefill buffer");
  }
  uint32_t extra = 3;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&extra, sizeof(extra), 0, &rc);
  check(rc == NOT_AVAILABLE, "buffer is not full before starting sender");
  START(sender, &rc);
  check(rc == NO_ERROR, "start sender");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow sender to block");
  GET_PROCESS_STATUS(sender, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the full buffer");
  SUSPEND(sender, &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a blocked APEX buffer sender");
  uint32_t value = 0;
  MESSAGE_SIZE_TYPE length = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 1 && !ran,
        "freeing one buffer slot reordered data or dispatched the sender");
  RESUME(sender, &rc);
  check(rc == NO_ERROR, "resume suspended sender");
  check(pok_thread_sleep(10000) == POK_ERRNO_OK, "allow resumed sender to run");
  check(ran, "resumed sender did not enqueue");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 2,
        "second buffered value changed");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && value == 99, "resumed sender value missing");
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the empty buffer");
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected an APEX buffer receiver");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped buffer receiver is not DORMANT");
  uint32_t value = 42;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR && !ran, "send dispatched the stopped receiver");
  MESSAGE_SIZE_TYPE length;
  value = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && !ran && length == sizeof(value) && value == 42,
        "stopped peer consumed the pending buffer message");

  check_sender_stop();
  check_sender_suspend();
  printf("[apex-process] Buffer sender and receiver lifecycle verified\n");
  finish();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = controller, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK,
        "controller create");
  RETURN_CODE_TYPE rc;
  BUFFER_NAME_TYPE name = "test";
  CREATE_BUFFER(name, sizeof(uint32_t), 2, FIFO, &buffer, &rc);
  check(rc == NO_ERROR, "create empty buffer");
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = waiter,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "waiter",
  };
  CREATE_PROCESS(&process, &peer, &rc);
  check(rc == NO_ERROR, "create receiver");
  START(peer, &rc);
  check(rc == NO_ERROR, "start receiver");
  process.ENTRY_POINT = sender;
  process.NAME[0] = 's';
  CREATE_PROCESS(&process, &send_stop_peer, &rc);
  check(rc == NO_ERROR, "create STOP sender");
  process.NAME[0] = 'r';
  CREATE_PROCESS(&process, &send_suspend_peer, &rc);
  check(rc == NO_ERROR, "create SUSPEND sender");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
