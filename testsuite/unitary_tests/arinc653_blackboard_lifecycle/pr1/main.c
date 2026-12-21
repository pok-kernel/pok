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

#include "../../apex-blackboard-read-check.h"

char *pok_blackboards_names[] = {"test", "second", "spare"};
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
static volatile bool_t waiting, ran, expiry_probe, expired;
static bool_t grant_before_expiry_probe;
static volatile unsigned completed_reads;
static volatile uint32_t expected_read = 42;

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void waiter(void) {
  waiting = TRUE;
  if (expiry_probe) {
    RETURN_CODE_TYPE rc;
    uint32_t value = 99;
    MESSAGE_SIZE_TYPE length = -1;
    READ_BLACKBOARD(board, 20000000, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == TIMED_OUT && length == 0 && value == 99,
          "expired read returned wrong length or changed payload");
    expired = TRUE;
    STOP_SELF();
  }
  const SYSTEM_TIME_TYPE timeout = grant_before_expiry_probe ? 100000000 : -2;
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = -1;
  uint32_t value = 0;
  READ_BLACKBOARD(board, timeout, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == expected_read,
        "blackboard reader did not get expected value");
  ran = TRUE;
  ++completed_reads;
  STOP_SELF();
}

static void verify_two_display_grants(PROCESS_ID_TYPE first,
                                      PROCESS_ID_TYPE second,
                                      bool_t redisplay) {
  const PROCESS_ID_TYPE readers[] = {first, second};
  RETURN_CODE_TYPE rc;
  BLACKBOARD_STATUS_TYPE queued;
  completed_reads = 0;
  expected_read = 42;
  CLEAR_BLACKBOARD(board, &rc);
  check(rc == NO_ERROR, "clear before broadcast probe");
  for (unsigned i = 0; i < 2; ++i) {
    START(readers[i], &rc);
    check(rc == NO_ERROR, "start broadcast reader");
  }
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow both readers to queue");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 2,
        "both broadcast readers must be queued");
  for (unsigned i = 0; i < 2; ++i) {
    SUSPEND(readers[i], &rc);
    check(rc == NO_ERROR, "suspend broadcast reader");
  }
  uint32_t value = 42;
  DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  check(rc == NO_ERROR && completed_reads == 0,
        "display returned a suspended reader");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 0,
        "broadcast must grant both readers");
  CLEAR_BLACKBOARD(board, &rc);
  check(rc == NO_ERROR && apex_blackboard_poll_is_empty(board),
        "fresh read saw cleared broadcast");
  for (unsigned i = 0; i < 2; ++i) {
    RESUME(readers[i], &rc);
    check(rc == NO_ERROR, "resume broadcast reader");
    check(pok_thread_sleep(1000) == POK_ERRNO_OK,
          "allow broadcast reader to run");
    check(completed_reads == i + 1,
          "one granted reader must return per RESUME");
    if (i == 0 && redisplay) {
      value = 73;
      expected_read = value;
      DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
      check(rc == NO_ERROR && completed_reads == 1,
            "redisplay returned the held reader");
      CLEAR_BLACKBOARD(board, &rc);
      check(rc == NO_ERROR && apex_blackboard_poll_is_empty(board),
            "fresh read saw cleared redisplay");
    }
  }
  check(apex_blackboard_poll_is_empty(board),
        "broadcast republished cleared data");
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  BLACKBOARD_NAME_TYPE spare = "spare";
  BLACKBOARD_ID_TYPE rejected_id = -1;
  CREATE_BLACKBOARD(spare, sizeof(uint32_t), &rejected_id, &rc);
  check(rc == INVALID_MODE && rejected_id == -1, "reject creation in NORMAL");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the empty blackboard");
  CLEAR_BLACKBOARD(2, &rc);
  check(rc == INVALID_PARAM, "clear accepted uncreated blackboard");
  CLEAR_BLACKBOARD(board, &rc);
  check(rc == NO_ERROR, "clear empty blackboard");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "clear disturbed blocked reader");
  BLACKBOARD_STATUS_TYPE queued;
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 1,
        "queued reader missing from status");
  check(apex_blackboard_check_empty_overflow(board),
        "overflowing read changed outputs or disturbed queued reader");
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected a blocked APEX blackboard reader");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 0,
        "stopped reader still counted");
  uint32_t value = 42;
  DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  check(rc == NO_ERROR && !ran, "display dispatched the held reader");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 0,
        "granted reader still counted");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped blackboard reader did not stay dormant");
  check(apex_blackboard_read_matches(board, 0, 42),
        "blackboard display was not retained");
  const BLACKBOARD_ID_TYPE invalid = board + 256;
  uint32_t rejected = 99;
  MESSAGE_SIZE_TYPE length = -1;
  DISPLAY_BLACKBOARD(invalid, (MESSAGE_ADDR_TYPE)&rejected, sizeof(rejected),
                     &rc);
  check(rc == INVALID_PARAM, "invalid blackboard display ID accepted");
  READ_BLACKBOARD(invalid, 0, (MESSAGE_ADDR_TYPE)&rejected, &length, &rc);
  check(rc == INVALID_PARAM && rejected == 99 && length == -1,
        "invalid blackboard read changed output");
  CLEAR_BLACKBOARD(invalid, &rc);
  check(rc == INVALID_PARAM, "invalid blackboard clear ID accepted");
  BLACKBOARD_STATUS_TYPE unavailable = {.EMPTY_INDICATOR = EMPTY,
                                        .MAX_MESSAGE_SIZE = 23,
                                        .WAITING_PROCESSES = 24};
  GET_BLACKBOARD_STATUS(2, &unavailable, &rc);
  check(rc == INVALID_PARAM && unavailable.EMPTY_INDICATOR == EMPTY &&
            unavailable.MAX_MESSAGE_SIZE == 23 &&
            unavailable.WAITING_PROCESSES == 24,
        "uncreated blackboard status changed output");
  BLACKBOARD_STATUS_TYPE live;
  GET_BLACKBOARD_STATUS(board, &live, &rc);
  check(rc == NO_ERROR && live.EMPTY_INDICATOR == OCCUPIED &&
            live.MAX_MESSAGE_SIZE == sizeof(value),
        "status of occupied blackboard");
  GET_BLACKBOARD_STATUS(invalid, &unavailable, &rc);
  check(rc == INVALID_PARAM && unavailable.EMPTY_INDICATOR == EMPTY &&
            unavailable.MAX_MESSAGE_SIZE == 23 &&
            unavailable.WAITING_PROCESSES == 24,
        "invalid blackboard status changed output");
  check(apex_blackboard_read_matches(board, 0, 42),
        "rejected blackboard operation changed the live board");
  CLEAR_BLACKBOARD(board, &rc);
  check(rc == NO_ERROR, "clear populated blackboard");
  GET_BLACKBOARD_STATUS(board, &live, &rc);
  check(rc == NO_ERROR && live.EMPTY_INDICATOR == EMPTY &&
            live.MAX_MESSAGE_SIZE == sizeof(value),
        "status of empty blackboard");
  READ_BLACKBOARD(board, 0, (MESSAGE_ADDR_TYPE)&rejected, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0 && rejected == 99,
        "cleared blackboard retained its message");
  expiry_probe = TRUE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start expiry reader");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow expiry reader to block");
  SUSPEND(peer, &rc);
  check(rc == NO_ERROR, "suspend expiry reader");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 1,
        "suspended reader missing before expiry");
  check(pok_thread_sleep(25000) == POK_ERRNO_OK,
        "allow read deadline to expire");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 0 && !expired,
        "expired suspended reader still counted or returned before RESUME");
  RESUME(peer, &rc);
  check(rc == NO_ERROR, "resume expired reader");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK,
        "allow expired reader to return");
  check(expired, "expired reader did not return after RESUME");
  expiry_probe = FALSE;
  grant_before_expiry_probe = TRUE;
  const PROCESS_ID_TYPE first_peer = peer;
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
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 1,
        "reader deadline expired before display");
  value = 42;
  DISPLAY_BLACKBOARD(board, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  check(rc == NO_ERROR && !ran, "display dispatched the held reader");
  GET_BLACKBOARD_STATUS(board, &queued, &rc);
  check(rc == NO_ERROR && queued.WAITING_PROCESSES == 0,
        "granted reader still counted");
  check(apex_blackboard_read_matches(board, 0, 42),
        "blackboard display was not retained");
  CLEAR_BLACKBOARD(board, &rc);
  check(rc == NO_ERROR && apex_blackboard_poll_is_empty(board),
        "fresh read saw cleared grant");
  check(pok_thread_sleep(120000) == POK_ERRNO_OK && !ran,
        "suspended grant did not stay pending past its deadline");
  RESUME(peer, &rc);
  check(rc == NO_ERROR, "resume blackboard reader");
  check(pok_thread_sleep(10000) == POK_ERRNO_OK, "allow resumed reader to run");
  check(ran, "resumed blackboard reader did not complete");
  check(apex_blackboard_poll_is_empty(board),
        "granted read made the cleared message visible again");
  check(apex_blackboard_short_message(board),
        "short display or invalid display length");
  verify_two_display_grants(first_peer, second_peer, FALSE);
  verify_two_display_grants(first_peer, second_peer, TRUE);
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
  BLACKBOARD_ID_TYPE rejected = -1;
  BLACKBOARD_NAME_TYPE unknown = "unknown";
  GET_BLACKBOARD_ID(unknown, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "reject unknown blackboard name");
  GET_BLACKBOARD_ID(name, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "reject uncreated blackboard name");
  CREATE_BLACKBOARD(name, 0, &rejected, &rc);
  check(rc == INVALID_PARAM && rejected == -1, "reject size 0");
  CREATE_BLACKBOARD(name, -1, &rejected, &rc);
  check(rc == INVALID_PARAM && rejected == -1, "reject size -1");
  CREATE_BLACKBOARD(name, 1025, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1, "reject size 1025");
  CREATE_BLACKBOARD(name, sizeof(uint32_t), &board, &rc);
  check(rc == NO_ERROR, "create empty blackboard");
  BLACKBOARD_ID_TYPE found = -1;
  GET_BLACKBOARD_ID(name, &found, &rc);
  check(rc == NO_ERROR && found == board, "look up created blackboard");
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
  CREATE_BLACKBOARD(second, 1021, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "reject remaining-storage overflow");
  CREATE_BLACKBOARD(second, sizeof(uint32_t), &second_board, &rc);
  check(rc == NO_ERROR, "create second blackboard");
  process.NAME[0] = 's';
  CREATE_PROCESS(&process, &second_peer, &rc);
  check(rc == NO_ERROR, "create second reader");
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
