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
static BUFFER_ID_TYPE buffer;
static PROCESS_ID_TYPE peer;
static volatile bool_t waiting, ran;

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    pok_shutdown();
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

  printf("[apex-process] Buffer receiver lifecycle verified\n");
  pok_shutdown();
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
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
