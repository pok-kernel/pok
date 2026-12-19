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

#include <arinc653/process.h>
#include <arinc653/semaphore.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_arinc653_semaphores_names[] = {"test"};
static SEMAPHORE_ID_TYPE sem;
static PROCESS_ID_TYPE peers[3];
static volatile bool_t waiting, ran;

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    pok_shutdown();
  }
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  waiting = TRUE;
  WAIT_SEMAPHORE(sem, INFINITE_TIME_VALUE, &rc);
  check(rc == NO_ERROR, "waiter did not obtain semaphore");
  ran = TRUE;
  STOP_SELF();
}

static void start_waiter(PROCESS_ID_TYPE peer) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  waiting = FALSE;
  ran = FALSE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start semaphore waiter");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the semaphore");
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  start_waiter(peers[0]);
  SUSPEND(peers[0], &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a semaphore waiter");
  RESUME(peers[0], &rc);
  check(rc == NO_ERROR, "RESUME rejected a suspended semaphore waiter");
  GET_PROCESS_STATUS(peers[0], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "RESUME canceled a still-pending semaphore wait");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR && ran, "resumed waiter did not get the signal");

  start_waiter(peers[1]);
  SUSPEND(peers[1], &rc);
  check(rc == NO_ERROR, "suspend second semaphore waiter");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR && !ran, "signaling made the suspended waiter run");
  GET_PROCESS_STATUS(peers[1], &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "granted waiter did not remain suspended");
  RESUME(peers[1], &rc);
  check(rc == NO_ERROR && ran, "resumed waiter lost its semaphore grant");

  start_waiter(peers[2]);
  STOP(peers[2], &rc);
  check(rc == NO_ERROR, "STOP rejected a semaphore waiter");
  GET_PROCESS_STATUS(peers[2], &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped semaphore waiter is not DORMANT");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR, "signal after stopping waiter");
  WAIT_SEMAPHORE(sem, 0, &rc);
  check(rc == NO_ERROR && !ran, "stopped peer consumed the semaphore");

  printf("[apex-process] Semaphore waiter lifecycle verified\n");
  pok_shutdown();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = controller, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK,
        "controller create");
  RETURN_CODE_TYPE rc;
  SEMAPHORE_NAME_TYPE name = "test";
  CREATE_SEMAPHORE(name, 0, 1, FIFO, &sem, &rc);
  check(rc == NO_ERROR, "create empty semaphore");
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = waiter,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "waiter",
  };
  for (unsigned i = 0; i < 3; ++i) {
    process.NAME[0] = 'a' + i;
    CREATE_PROCESS(&process, &peers[i], &rc);
    check(rc == NO_ERROR, "create waiter");
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
