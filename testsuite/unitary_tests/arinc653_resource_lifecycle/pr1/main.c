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

char *pok_arinc653_semaphores_names[] = {"test", "late", "zero", "priority"};
static SEMAPHORE_ID_TYPE sem, priority_sem;
static SEMAPHORE_ID_TYPE ordering_sem = -1;
static volatile PROCESS_ID_TYPE granted = -1;
static PROCESS_ID_TYPE peers[4];
static SYSTEM_TIME_TYPE timeout;
static RETURN_CODE_TYPE expected_result;
static volatile bool_t waiting, ran;

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  if (ordering_sem >= 0) {
    PROCESS_ID_TYPE self;
    GET_MY_ID(&self, &rc);
    check(rc == NO_ERROR, "identify ordering waiter");
    WAIT_SEMAPHORE(ordering_sem, -2, &rc);
    check(rc == NO_ERROR, "ordering waiter did not get a token");
    granted = self;
    STOP_SELF();
    check(FALSE, "ordering waiter STOP_SELF returned");
  }
  waiting = TRUE;
  WAIT_SEMAPHORE(sem, timeout, &rc);
  check(rc == expected_result, "waiter returned wrong result");
  ran = TRUE;
  STOP_SELF();
}

static void start_waiter(PROCESS_ID_TYPE peer, SYSTEM_TIME_TYPE delay,
                         RETURN_CODE_TYPE result) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  timeout = delay;
  expected_result = result;
  waiting = FALSE;
  ran = FALSE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start semaphore waiter");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the semaphore");
}

static void verify_order(SEMAPHORE_ID_TYPE target, PROCESS_ID_TYPE first,
                         PROCESS_ID_TYPE second, PROCESS_ID_TYPE expected) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  ordering_sem = target;
  START(first, &rc);
  check(rc == NO_ERROR, "start first ordering waiter");
  GET_PROCESS_STATUS(first, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "first ordering waiter did not block");
  START(second, &rc);
  check(rc == NO_ERROR, "start second ordering waiter");
  GET_PROCESS_STATUS(second, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "second ordering waiter did not block");
  granted = -1;
  SIGNAL_SEMAPHORE(target, &rc);
  check(rc == NO_ERROR && granted == expected, "wrong first semaphore grant");
  granted = -1;
  SIGNAL_SEMAPHORE(target, &rc);
  check(rc == NO_ERROR && granted == (expected == first ? second : first),
        "wrong second semaphore grant");
  ordering_sem = -1;
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  SEMAPHORE_NAME_TYPE late = "late";
  SEMAPHORE_ID_TYPE rejected = -1;
  CREATE_SEMAPHORE(late, 0, 1, FIFO, &rejected, &rc);
  check(rc == INVALID_MODE && rejected == -1, "new semaphore in NORMAL");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "clock before timeout test");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR, "seed token before overflowing wait");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ACTION, "signal at positive semaphore maximum");
  SEMAPHORE_STATUS_TYPE snapshot;
  GET_SEMAPHORE_STATUS(sem, &snapshot, &rc);
  check(rc == NO_ERROR && snapshot.CURRENT_VALUE == 1 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 0,
        "semaphore status with available token");
  GET_SEMAPHORE_STATUS(-1, &snapshot, &rc);
  check(rc == INVALID_PARAM && snapshot.CURRENT_VALUE == 1 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 0,
        "invalid semaphore status preserves output");
  WAIT_SEMAPHORE(sem, 0x7fffffffffffffffLL, &rc);
  check(rc == INVALID_PARAM, "reject overflowing semaphore deadline");
  WAIT_SEMAPHORE(sem, 0, &rc);
  check(rc == NO_ERROR, "overflowing wait must not consume the token");
  start_waiter(peers[0], 4294967296001LL, NO_ERROR);
  GET_SEMAPHORE_STATUS(sem, &snapshot, &rc);
  check(rc == NO_ERROR && snapshot.CURRENT_VALUE == 0 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 1,
        "semaphore status with queued waiter");
  RESUME(peers[0], &rc);
  check(rc == NO_ACTION, "RESUME of unsuspended semaphore waiter");
  GET_PROCESS_STATUS(peers[0], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "RESUME disturbed an unsuspended semaphore wait");
  SUSPEND(peers[0], &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a semaphore waiter");
  RESUME(peers[0], &rc);
  check(rc == NO_ERROR, "RESUME rejected a suspended semaphore waiter");
  GET_PROCESS_STATUS(peers[0], &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "RESUME canceled a still-pending semaphore wait");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR && ran, "resumed waiter did not get the signal");

  start_waiter(peers[1], 100000000, NO_ERROR);
  SUSPEND(peers[1], &rc);
  check(rc == NO_ERROR, "suspend second semaphore waiter");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR && !ran, "signaling made the suspended waiter run");
  GET_SEMAPHORE_STATUS(sem, &snapshot, &rc);
  check(rc == NO_ERROR && snapshot.CURRENT_VALUE == 0 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 0,
        "granted waiter is not queued and token is reserved");
  GET_PROCESS_STATUS(peers[1], &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "granted waiter did not remain suspended");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK, "wait past grant deadline");
  check(!ran, "granted waiter ran without RESUME");
  RESUME(peers[1], &rc);
  check(rc == NO_ERROR && ran, "resumed waiter lost its semaphore grant");

  start_waiter(peers[2], 100000000, NO_ERROR);
  STOP(peers[2], &rc);
  check(rc == NO_ERROR, "STOP rejected a semaphore waiter");
  GET_PROCESS_STATUS(peers[2], &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped semaphore waiter is not DORMANT");
  GET_SEMAPHORE_STATUS(sem, &snapshot, &rc);
  check(rc == NO_ERROR && snapshot.CURRENT_VALUE == 0 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 0,
        "stopped waiter is not queued and no token was created");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR, "signal after stopping waiter");
  WAIT_SEMAPHORE(sem, 0, &rc);
  check(rc == NO_ERROR && !ran, "stopped peer consumed the semaphore");

  start_waiter(peers[3], 100000000, TIMED_OUT);
  SUSPEND(peers[3], &rc);
  check(rc == NO_ERROR, "suspend expiring timed waiter");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK,
        "wait past semaphore deadline");
  GET_SEMAPHORE_STATUS(sem, &snapshot, &rc);
  check(rc == NO_ERROR && snapshot.CURRENT_VALUE == 0 &&
            snapshot.MAXIMUM_VALUE == 1 && snapshot.WAITING_PROCESSES == 0,
        "expired waiter is not queued before RESUME");
  SIGNAL_SEMAPHORE(sem, &rc);
  check(rc == NO_ERROR && !ran, "signal after expiry dispatched a waiter");
  RESUME(peers[3], &rc);
  check(rc == NO_ERROR && ran, "resumed expired waiter did not return");
  WAIT_SEMAPHORE(sem, 0, &rc);
  check(rc == NO_ERROR, "expired waiter consumed a later token");

  verify_order(sem, peers[2], peers[0], peers[2]);
  verify_order(priority_sem, peers[2], peers[0], peers[0]);
  verify_order(priority_sem, peers[1], peers[0], peers[1]);

  printf("[apex-process] Semaphore waiter lifecycle verified\n");
  finish();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = controller, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK,
        "controller create");
  RETURN_CODE_TYPE rc;
  SEMAPHORE_NAME_TYPE name = "test";
  SEMAPHORE_NAME_TYPE zero_name = "zero";
  SEMAPHORE_ID_TYPE zero_id = -1;
  CREATE_SEMAPHORE(zero_name, 0, -1, FIFO, &zero_id, &rc);
  check(rc == INVALID_PARAM && zero_id == -1,
        "reject negative semaphore maximum");
  CREATE_SEMAPHORE(zero_name, 0, 0, FIFO, &zero_id, &rc);
  check(rc == NO_ERROR && zero_id >= 0, "create zero-capacity semaphore");
  SIGNAL_SEMAPHORE(zero_id, &rc);
  check(rc == NO_ACTION, "signal zero-capacity semaphore");
  WAIT_SEMAPHORE(zero_id, 0, &rc);
  check(rc == NOT_AVAILABLE, "poll zero-capacity semaphore");
  SEMAPHORE_ID_TYPE found = -1;
  GET_SEMAPHORE_ID(name, &found, &rc);
  check(rc == INVALID_CONFIG && found == -1, "lookup before creation");
  CREATE_SEMAPHORE(name, 0, 1, FIFO, &sem, &rc);
  check(rc == NO_ERROR, "create empty semaphore");
  GET_SEMAPHORE_ID(name, &found, &rc);
  check(rc == NO_ERROR && found == sem, "lookup after creation");
  SEMAPHORE_NAME_TYPE priority_name = "priority";
  CREATE_SEMAPHORE(priority_name, 0, 1, PRIORITY, &priority_sem, &rc);
  check(rc == NO_ERROR, "create priority semaphore");
  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = waiter,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "waiter",
  };
  for (unsigned i = 0; i < 4; ++i) {
    process.NAME[0] = 'a' + i;
    process.BASE_PRIORITY = i == 2 ? 9 : 10;
    CREATE_PROCESS(&process, &peers[i], &rc);
    check(rc == NO_ERROR, "create waiter");
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
