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

#include <arinc653/blackboard.h>
#include <arinc653/process.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_blackboards_names[] = {"test", "second"};
static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static BLACKBOARD_ID_TYPE board, second_board;
static PROCESS_ID_TYPE peer, second_peer;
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
  READ_BLACKBOARD(board, 100000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 42,
        "blackboard reader did not get expected value");
  ran = TRUE;
  STOP_SELF();
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the empty blackboard");
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected a blocked APEX blackboard reader");
  uint32_t value = 42;
  DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  check(rc == NO_ERROR && !ran, "display dispatched the held reader");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped blackboard reader did not stay dormant");
  MESSAGE_SIZE_TYPE length = 0;
  value = 0;
  READ_BLACKBOARD(board, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 42,
        "blackboard display was not retained");
  peer = second_peer;
  board = second_board;
  waiting = FALSE;
  ran = FALSE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start second reader");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow second reader to block");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "second reader did not enter the blackboard wait");
  SUSPEND(peer, &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a blocked APEX blackboard reader");
  value = 42;
  DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  check(rc == NO_ERROR && !ran, "display dispatched the held reader");
  RESUME(peer, &rc);
  check(rc == NO_ERROR, "resume blackboard reader");
  check(pok_thread_sleep(10000) == POK_ERRNO_OK, "allow resumed reader to run");
  check(ran, "resumed blackboard reader did not complete");
  length = 0;
  value = 0;
  READ_BLACKBOARD(board, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 42,
        "blackboard display was not retained");
  printf("[apex-process] Blackboard lifecycle verified\n");
  finish();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = controller, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK,
        "controller create");
  RETURN_CODE_TYPE rc;
  BLACKBOARD_NAME_TYPE name = "test";
  CREATE_BLACKBOARD(name, sizeof(uint32_t), &board, &rc);
  check(rc == NO_ERROR, "create empty blackboard");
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
  BLACKBOARD_NAME_TYPE second = "second";
  CREATE_BLACKBOARD(second, sizeof(uint32_t), &second_board, &rc);
  check(rc == NO_ERROR, "create second blackboard");
  process.NAME[0] = 's';
  CREATE_PROCESS(&process, &second_peer, &rc);
  check(rc == NO_ERROR, "create second reader");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
