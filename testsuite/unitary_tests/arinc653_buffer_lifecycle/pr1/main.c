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

#include "../../apex-buffer-capacity-check.h"
#include <arinc653/buffer.h>
#include <arinc653/process.h>
#if defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE) ||                         \
    defined(POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE) ||                       \
    defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE) ||                      \
    defined(POK_APEX_BUFFER_COPY_WAITER_PROBE)
#include <arinc653/time.h>
#endif
#include <core/partition.h>
#ifdef POK_NEEDS_BUFFER_BLOCKING
#include <core/semaphore.h>
#endif
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_buffers_names[] = {"test", "late", "wide"};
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
static bool_t expect_sender_timeout, expect_receiver_timeout;

static void check(bool_t valid, const char *why) {
  if (!valid) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

#if defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE) ||                         \
    defined(POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE) ||                       \
    defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE) ||                      \
    defined(POK_APEX_BUFFER_COPY_WAITER_PROBE)
static volatile bool_t pause_transfer, at_copy_boundary;
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
static bool_t poll_transfer;
#endif

#ifdef POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE
void pok_buffer_test_after_publish(void) {
#elif defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE)
void pok_buffer_test_before_publish(void) {
#else
void pok_buffer_test_before_copy(void) {
#endif
  if (!pause_transfer)
    return;
  pause_transfer = FALSE;
  at_copy_boundary = TRUE;
  RETURN_CODE_TYPE rc;
#ifdef POK_APEX_BUFFER_COPY_WAITER_PROBE
  TIMED_WAIT(40000000, &rc);
  check(rc == NO_ERROR, "copy lock holder could not finish its pause");
#else
  TIMED_WAIT(500000000, &rc);
  check(FALSE, "stopped buffer probe worker resumed");
#endif
}

#ifndef POK_APEX_BUFFER_COPY_WAITER_PROBE
static void check_stop_during_send(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  ran = FALSE;
  pause_transfer = TRUE;
  at_copy_boundary = FALSE;
  START(send_suspend_peer, &rc);
  check(rc == NO_ERROR, "start buffer probe sender");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK,
        "allow buffer probe sender to run");
  GET_PROCESS_STATUS(send_suspend_peer, &status, &rc);
  check(rc == NO_ERROR && at_copy_boundary && status.PROCESS_STATE == WAITING,
        "sender did not pause at the buffer probe");
  STOP(send_suspend_peer, &rc);
  check(rc == NO_ERROR, "STOP rejected the buffer probe sender");
  GET_PROCESS_STATUS(send_suspend_peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT && !ran,
        "buffer probe sender did not stop");

  uint32_t value = 0;
  MESSAGE_SIZE_TYPE length;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
#ifdef POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE
  check(rc == NO_ERROR && length == sizeof(value) && value == 99,
        "STOP after publication left the message inaccessible");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0, "published message was duplicated");
#elif defined(POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE)
  check(rc == NOT_AVAILABLE && length == 0,
        "unstaged send became visible after STOP");
  for (uint32_t expected = 42; expected <= 43; ++expected) {
    value = expected;
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "unstaged send STOP leaked a slot");
  }
  for (uint32_t expected = 42; expected <= 43; ++expected) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && length == sizeof(value) && value == expected,
          "unstaged send STOP changed FIFO order");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0, "unstaged send left extra data");
#elif defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE)
  check(rc == NO_ERROR && length == sizeof(value) && value == 99,
        "STOP between mutation and publication stranded the message");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0, "recovered message was duplicated");
#else
  check(rc == NOT_AVAILABLE && length == 0, "pre-copy sender wrote a message");
  value = 42;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "STOP before copy left the buffer unavailable");
#endif
}

#ifdef POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE
static void check_stop_before_receive_publication(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  for (uint32_t value = 42; value <= 43; ++value) {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "fill buffer for staged receive");
  }
  ran = FALSE;
  at_copy_boundary = FALSE;
  pause_transfer = TRUE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start staged receiver");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow receive mutation");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && at_copy_boundary && status.PROCESS_STATE == WAITING,
        "receiver did not pause before publication");
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected staged receiver");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT && !ran,
        "staged receiver did not stop");

  uint32_t value = 44;
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NOT_AVAILABLE, "unstaged receive STOP freed an occupied slot");
  const uint32_t first = 42, last = 43;
#else
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "staged receive STOP did not publish freed slot");
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NOT_AVAILABLE, "staged receive STOP published a duplicate slot");
  const uint32_t first = 43, last = 44;
#endif
  MESSAGE_SIZE_TYPE length;
  for (uint32_t expected = first; expected <= last; ++expected) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && length == sizeof(value) && value == expected,
          "staged receive STOP changed surviving FIFO messages");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "staged receive STOP left an extra message");
}
#endif

#ifdef POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE
static void check_stop_before_receive_copy(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  /* The sender probe left value 42 in the first slot. Fill the second. */
  uint32_t value = 77;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "fill second slot for pre-copy receive");
  ran = FALSE;
  at_copy_boundary = FALSE;
  pause_transfer = TRUE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start pre-copy receiver");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow receive acquisition");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && at_copy_boundary && status.PROCESS_STATE == WAITING,
        "receiver did not reach pre-copy boundary");
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected pre-copy receiver");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT && !ran,
        "pre-copy receiver did not stop");
  MESSAGE_SIZE_TYPE length;
  const uint32_t expected[] = {42, 77};
  for (unsigned i = 0; i < 2; ++i) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && length == sizeof(value) && value == expected[i],
          "pre-copy receiver STOP lost or reordered messages");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "pre-copy receiver STOP duplicated a message");
}
#endif
#endif
#endif

static void check_buffer_waiters(MESSAGE_RANGE_TYPE count) {
  BUFFER_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_BUFFER_STATUS(buffer, &status, &rc);
  check(rc == NO_ERROR && status.WAITING_PROCESSES == count,
        "buffer status reports the wrong waiter count");
}

static void waiter(void) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = -1;
  uint32_t value = 99;
  waiting = TRUE;
  const SYSTEM_TIME_TYPE timeout =
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
      poll_transfer ? 0 : 100000000;
#elif defined(POK_NEEDS_BUFFER_BLOCKING)
      100000000;
#else
      expect_receiver_timeout ? 100000000 : 4294967296001LL;
#endif
  RECEIVE_BUFFER(buffer, timeout, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (expect_receiver_timeout)
    check(rc == TIMED_OUT && length == 0 && value == 99,
          "retry receiver changed its output or did not time out");
  else
    check(rc == NO_ERROR && length == sizeof(value) && value == 42,
          "buffer waiter did not get expected value");
  ran = TRUE;
  STOP_SELF();
}

static void sender(void) {
  RETURN_CODE_TYPE rc;
  uint32_t value = 99;
  waiting = TRUE;
  const SYSTEM_TIME_TYPE timeout =
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
      poll_transfer ? 0 : 100000000;
#else
      100000000;
#endif
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), timeout, &rc);
  check(rc == (expect_sender_timeout ? TIMED_OUT : NO_ERROR),
        "blocked sender returned the wrong result");
  ran = TRUE;
  STOP_SELF();
}

#ifdef POK_APEX_BUFFER_COPY_WAITER_PROBE
static void check_copy_lock_waiter(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  pause_transfer = TRUE;
  START(send_stop_peer, &rc);
  check(rc == NO_ERROR, "start copy lock holder");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow copy lock acquisition");
  check(at_copy_boundary, "first sender did not acquire the copy lock");
  check_buffer_waiters(0);

  START(send_suspend_peer, &rc);
  check(rc == NO_ERROR, "start copy lock waiter");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow copy lock wait");
  GET_PROCESS_STATUS(send_suspend_peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "second sender did not block on the copy lock");
  check_buffer_waiters(1);
#ifdef POK_APEX_BUFFER_STOP_WHILE_COPY_WAITING_PROBE
  STOP(send_suspend_peer, &rc);
  check(rc == NO_ERROR, "STOP rejected copy lock waiter");
  GET_PROCESS_STATUS(send_suspend_peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped copy lock waiter not dormant");
  check_buffer_waiters(0);
  check(pok_thread_sleep(50000) == POK_ERRNO_OK,
        "allow copy lock owner to publish");
  uint32_t value = 77;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "STOP while waiting for copy lock leaked sender slot");
  MESSAGE_SIZE_TYPE length;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 99,
        "copy lock owner message missing");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 77,
        "recovered slot message missing");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "stopped copy lock waiter published a message");
#else

  check(pok_thread_sleep(50000) == POK_ERRNO_OK,
        "allow both senders to complete");
  check_buffer_waiters(0);
  uint32_t value;
  MESSAGE_SIZE_TYPE length;
  for (unsigned i = 0; i < 2; ++i) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && length == sizeof(value) && value == 99,
          "copy lock contention lost a message");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "copy lock contention added a message");
#endif
}
#endif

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
  check_buffer_waiters(1);
  STOP(sender, &rc);
  check(rc == NO_ERROR, "STOP rejected a blocked APEX buffer sender");
  check_buffer_waiters(0);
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

static void check_expired_sender_status(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  const PROCESS_ID_TYPE sender_id = send_stop_peer;
  expect_sender_timeout = TRUE;
  waiting = FALSE;
  ran = FALSE;
  for (uint32_t value = 1; value <= 2; ++value) {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "fill buffer before expiry");
  }
  START(sender_id, &rc);
  check(rc == NO_ERROR, "start finite sender");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow finite sender to block");
  GET_PROCESS_STATUS(sender_id, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "finite sender did not block");
  SUSPEND(sender_id, &rc);
  check(rc == NO_ERROR, "suspend finite sender");
  check_buffer_waiters(1);
  check(pok_thread_sleep(120000) == POK_ERRNO_OK,
        "pass finite sender deadline");
  GET_PROCESS_STATUS(sender_id, &status, &rc);
  check(rc == NO_ERROR && !ran && status.PROCESS_STATE == WAITING,
        "finite sender ran while suspended");
  check_buffer_waiters(0);
  RESUME(sender_id, &rc);
  check(rc == NO_ERROR, "resume expired sender");
  check(pok_thread_sleep(10000) == POK_ERRNO_OK, "let expired sender return");
  check(ran, "expired sender did not return");
  check_buffer_waiters(0);

  uint32_t value;
  MESSAGE_SIZE_TYPE length;
  for (uint32_t expected = 1; expected <= 2; ++expected) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && length == sizeof(value) && value == expected,
          "expired sender changed queued data");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0, "expired sender added a message");
  expect_sender_timeout = FALSE;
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
  check_buffer_waiters(1);
  SUSPEND(sender, &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a blocked APEX buffer sender");
  check_buffer_waiters(1);
  uint32_t value = 0;
  MESSAGE_SIZE_TYPE length = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 1 && !ran,
        "freeing one buffer slot reordered data or dispatched the sender");
  check_buffer_waiters(0);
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

#ifndef POK_NEEDS_BUFFER_BLOCKING
static void check_sender_retry_deadline(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  const PROCESS_ID_TYPE sender_id = send_suspend_peer;
  expect_sender_timeout = TRUE;
  waiting = FALSE;
  ran = FALSE;
  uint32_t value = 1;
  for (unsigned i = 0; i < 2; ++i) {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "fill buffer before retry test");
  }
  START(sender_id, &rc);
  check(rc == NO_ERROR, "start retry sender");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow retry sender to block");
  GET_PROCESS_STATUS(sender_id, &status, &rc);
  check(rc == NO_ERROR && waiting && status.PROCESS_STATE == WAITING,
        "retry sender did not block");
  SUSPEND(sender_id, &rc);
  check(rc == NO_ERROR, "suspend retry sender");

  MESSAGE_SIZE_TYPE length;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR, "wake retry sender");
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "refill before retry sender runs");
  check(pok_thread_sleep(65000) == POK_ERRNO_OK, "delay retry sender");
  RESUME(sender_id, &rc);
  check(rc == NO_ERROR && !ran, "retry sender returned too early");
  check(pok_thread_sleep(55000) == POK_ERRNO_OK, "cross original deadline");
  check(ran, "retry sender restarted its timeout");

  for (unsigned i = 0; i < 2; ++i) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && value == 1, "retry timeout changed queued data");
  }
}

static void check_receiver_retry_deadline(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  expect_receiver_timeout = TRUE;
  waiting = FALSE;
  ran = FALSE;
  START(peer, &rc);
  check(rc == NO_ERROR, "start retry receiver");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK,
        "allow retry receiver to block");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && status.PROCESS_STATE == WAITING,
        "retry receiver did not block");
  SUSPEND(peer, &rc);
  check(rc == NO_ERROR, "suspend retry receiver");

  uint32_t value = 42;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR, "wake retry receiver");
  MESSAGE_SIZE_TYPE length;
  value = 0;
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && length == sizeof(value) && value == 42,
        "drain before generic retry receiver runs");
  check(pok_thread_sleep(65000) == POK_ERRNO_OK, "delay retry receiver");
  RESUME(peer, &rc);
  check(rc == NO_ERROR && !ran, "retry receiver returned too early");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "retry receiver did not wait again");
  check(pok_thread_sleep(55000) == POK_ERRNO_OK, "cross receive deadline");
  check(ran, "retry receiver restarted its timeout");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0, "retry receiver left a message");
}

#else
static bool_t check_reservation(bool_t sending, bool_t cancel) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  const PROCESS_ID_TYPE worker = sending ? send_suspend_peer : peer;
  uint32_t value = 42;
  MESSAGE_SIZE_TYPE length;
  waiting = FALSE;
  ran = FALSE;
  if (sending) {
    for (unsigned i = 0; i < 2; ++i) {
      SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
      check(rc == NO_ERROR, "fill reservation buffer");
    }
  }
  START(worker, &rc);
  check(rc == NO_ERROR, "start reservation worker");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "allow worker to block");
  GET_PROCESS_STATUS(worker, &status, &rc);
  check(rc == NO_ERROR && waiting && status.PROCESS_STATE == WAITING,
        "reservation worker did not block");
  SUSPEND(worker, &rc);
  check(rc == NO_ERROR, "suspend reservation worker");

  if (sending) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && value == 42, "free slot for reservation");
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NOT_AVAILABLE, "later sender took a reserved slot");
  } else {
    SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
    check(rc == NO_ERROR, "send message for reservation");
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NOT_AVAILABLE && length == 0,
          "later receiver took a reserved message");
  }

  check_buffer_waiters(0);
  if (cancel) {
    STOP(worker, &rc);
    check(rc == NO_ERROR, "STOP rejected granted buffer worker");
    GET_PROCESS_STATUS(worker, &status, &rc);
    check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT && !ran,
          "granted worker did not stop");
    bool_t recovered;
    if (sending) {
      value = 43;
      SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
      recovered = rc == NO_ERROR;
      check(recovered || rc == NOT_AVAILABLE, "unexpected send after STOP");
      RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
      check(rc == NO_ERROR && length == sizeof(value) && value == 42,
            "STOP changed queued message");
      if (recovered) {
        RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
        check(rc == NO_ERROR && length == sizeof(value) && value == 43,
              "reclaimed slot changed queued message");
      }
    } else {
      value = 99;
      RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
      recovered = rc == NO_ERROR;
      check(recovered ? (value == 42 && length == sizeof(value))
                      : (rc == NOT_AVAILABLE && length == 0 && value == 99),
            "unexpected receive after STOP");
    }
    if (!recovered)
      printf("[apex-process] STOP lost a reserved buffer %s\n",
             sending ? "slot" : "message");
    return recovered;
  }

  check(pok_thread_sleep(120000) == POK_ERRNO_OK, "pass original deadline");
  check(!ran, "reservation worker ran before RESUME");
  RESUME(worker, &rc);
  check(rc == NO_ERROR, "resume reserved worker");
  check(pok_thread_sleep(10000) == POK_ERRNO_OK,
        "allow reserved worker to run");
  check(ran, "reserved worker could not complete its transfer");
  if (sending) {
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && value == 42, "reserved send changed queued frame");
    RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
    check(rc == NO_ERROR && value == 99, "reserved sender value missing");
  }
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NOT_AVAILABLE && length == 0,
        "reservation left an extra message");
  return TRUE;
}
#endif

#ifdef POK_NEEDS_BUFFER_BLOCKING
static pok_sem_id_t completion_count, completion_lock;

static void check_paired_completion(void) {
  check(pok_sem_complete_buffer(completion_count, completion_count) ==
            POK_ERRNO_EINVAL,
        "paired completion accepted the same semaphore twice");
  check(pok_sem_complete_buffer(completion_count, (pok_sem_id_t)255) ==
            POK_ERRNO_EINVAL,
        "paired completion accepted an out-of-range copy lock");
  check(pok_sem_complete_buffer(completion_count, completion_lock) ==
            POK_ERRNO_READY,
        "paired completion accepted an unlocked copy semaphore");
  check(pok_sem_trywait(completion_count) == POK_ERRNO_UNAVAILABLE,
        "rejected completion published a count");
  check(pok_sem_trywait(completion_lock) == POK_ERRNO_OK,
        "rejected completion changed the copy lock");

  check(pok_sem_signal_apex(completion_count) == POK_ERRNO_OK,
        "fill paired publication count");
  check(pok_sem_complete_buffer(completion_count, completion_lock) ==
            POK_ERRNO_READY,
        "paired completion accepted a full publication count");
  check(pok_sem_trywait(completion_lock) == POK_ERRNO_UNAVAILABLE,
        "rejected publication released the copy lock");
  check(pok_sem_trywait(completion_count) == POK_ERRNO_OK &&
            pok_sem_trywait(completion_count) == POK_ERRNO_UNAVAILABLE,
        "rejected publication changed the count");

  check(pok_sem_complete_buffer(completion_count, completion_lock) ==
            POK_ERRNO_OK,
        "valid paired completion failed");
  check(pok_sem_trywait(completion_count) == POK_ERRNO_OK &&
            pok_sem_trywait(completion_count) == POK_ERRNO_UNAVAILABLE &&
            pok_sem_trywait(completion_lock) == POK_ERRNO_OK &&
            pok_sem_trywait(completion_lock) == POK_ERRNO_UNAVAILABLE,
        "valid paired completion did not publish exactly once");
}
#endif

static void check_buffer_occupancy(MESSAGE_RANGE_TYPE count) {
  BUFFER_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_BUFFER_STATUS(buffer, &status, &rc);
  check(rc == NO_ERROR && status.NB_MESSAGE == count &&
            status.MAX_NB_MESSAGE == 2 && status.MAX_MESSAGE_SIZE == 4,
        "buffer status reports the wrong occupancy or dimensions");
}

static void controller(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  BUFFER_NAME_TYPE late = "late";
  BUFFER_ID_TYPE rejected = -1;
  CREATE_BUFFER(late, 4, 2, FIFO, &rejected, &rc);
  check(rc == INVALID_MODE && rejected == -1, "new buffer created in NORMAL");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && waiting && !ran && status.PROCESS_STATE == WAITING,
        "peer has not blocked on the empty buffer");
  check_buffer_waiters(1);
  STOP(peer, &rc);
  check(rc == NO_ERROR, "STOP rejected an APEX buffer receiver");
  GET_PROCESS_STATUS(peer, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped buffer receiver is not DORMANT");
  check_buffer_waiters(0);
  APEX_BYTE oversized[sizeof(uint32_t) + 1] = {0};
  SEND_BUFFER(buffer, oversized, sizeof(oversized), 0, &rc);
  check(rc == INVALID_PARAM, "oversized buffer send was accepted");
  SEND_BUFFER(buffer, oversized, sizeof(uint32_t), -2, &rc);
  check(rc == INVALID_PARAM, "invalid send timeout was accepted");
  SEND_BUFFER(buffer + 256, oversized, sizeof(uint32_t), 0, &rc);
  check(rc == INVALID_PARAM, "invalid send ID was narrowed");
  check(pok_thread_sleep(1000) == POK_ERRNO_OK, "clock before overflow check");
  SEND_BUFFER(buffer, oversized, sizeof(uint32_t), 0x7fffffffffffffffLL, &rc);
  check(rc == INVALID_PARAM, "overflowing buffer send timeout was accepted");
  uint32_t value = 42;
  SEND_BUFFER(buffer, (MESSAGE_ADDR_TYPE)&value, sizeof(value), 0, &rc);
  check(rc == NO_ERROR && !ran, "send dispatched the stopped receiver");
  MESSAGE_SIZE_TYPE length = 99;
  value = 0;
  RECEIVE_BUFFER(buffer, 0x7fffffffffffffffLL, (MESSAGE_ADDR_TYPE)&value,
                 &length, &rc);
  check(rc == INVALID_PARAM && length == 99 && value == 0,
        "overflowing receive timeout changed the outputs");
  RECEIVE_BUFFER(buffer, -2, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == INVALID_PARAM && length == 99 && value == 0,
        "invalid receive timeout changed the outputs");
  RECEIVE_BUFFER(buffer + 256, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == INVALID_PARAM && length == 99 && value == 0,
        "invalid receive ID was narrowed");
  RECEIVE_BUFFER(buffer, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  check(rc == NO_ERROR && !ran && length == sizeof(value) && value == 42,
        "stopped peer consumed the pending buffer message");

  check_buffer_occupancy(0);
  APEX_BYTE partial[] = {7, 8, 9};
  APEX_BYTE out[] = {99, 99, 99, 99};
  SEND_BUFFER(buffer, partial, 1, 0, &rc);
  check(rc == NO_ERROR, "send one-byte buffer message");
  check_buffer_occupancy(1);
  SEND_BUFFER(buffer, partial, 3, 0, &rc);
  check(rc == NO_ERROR, "send three-byte buffer message");
  check_buffer_occupancy(2);
  SEND_BUFFER(buffer, partial, 2, 0, &rc);
  check(rc == NOT_AVAILABLE, "short messages did not fill two slots");
  RECEIVE_BUFFER(buffer, 0, out, &length, &rc);
  check(rc == NO_ERROR && length == 1 && out[0] == 7 && out[1] == 99,
        "receive one-byte buffer message");
  SEND_BUFFER(buffer, partial + 1, 2, 0, &rc);
  check(rc == NO_ERROR, "refill wrapped buffer slot");
  check_buffer_occupancy(2);
  RECEIVE_BUFFER(buffer, 0, out, &length, &rc);
  check(rc == NO_ERROR && length == 3 && out[2] == 9 && out[3] == 99,
        "receive three-byte buffer message");
  RECEIVE_BUFFER(buffer, 0, out, &length, &rc);
  check(rc == NO_ERROR && length == 2 && out[0] == 8 && out[1] == 9 &&
            out[2] == 9,
        "receive two-byte buffer message from wrapped slot");

  check_buffer_occupancy(0);
  check_sender_stop();
  check_sender_suspend();
  check_expired_sender_status();
#ifdef POK_NEEDS_BUFFER_BLOCKING
  check_paired_completion();
  check_reservation(TRUE, FALSE);
  check_reservation(FALSE, FALSE);
  const bool_t recovered_slot = check_reservation(TRUE, TRUE);
  const bool_t recovered_message = check_reservation(FALSE, TRUE);
  check(recovered_slot && recovered_message, "STOP did not release its grant");
#if defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE) ||                         \
    defined(POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE) ||                       \
    defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE) ||                      \
    defined(POK_APEX_BUFFER_COPY_WAITER_PROBE)
#ifdef POK_APEX_BUFFER_COPY_WAITER_PROBE
  check_copy_lock_waiter();
#else
  check_stop_during_send();
#ifdef POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE
  check_stop_before_receive_copy();
#elif defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE)
  check_stop_before_receive_publication();
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
  poll_transfer = TRUE;
  check_stop_during_send();
  check_stop_before_receive_publication();
#endif
#endif
#endif
#endif
#else
  check_sender_retry_deadline();
  check_receiver_retry_deadline();
#endif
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
  BUFFER_ID_TYPE rejected = -1;
  BUFFER_STATUS_TYPE unavailable = {.NB_MESSAGE = 23,
                                    .MAX_NB_MESSAGE = 24,
                                    .MAX_MESSAGE_SIZE = 25,
                                    .WAITING_PROCESSES = 26};
  GET_BUFFER_STATUS(0, &unavailable, &rc);
  check(rc == INVALID_PARAM && unavailable.NB_MESSAGE == 23 &&
            unavailable.MAX_NB_MESSAGE == 24 &&
            unavailable.MAX_MESSAGE_SIZE == 25 &&
            unavailable.WAITING_PROCESSES == 26,
        "uncreated buffer status changed the output");
  GET_BUFFER_ID(name, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "lookup exposed uncreated buffer");
  CREATE_BUFFER(name, 0, 2, FIFO, &rejected, &rc);
  check(rc == INVALID_PARAM && rejected == -1,
        "invalid buffer dimensions changed output");
  CREATE_BUFFER(name, 1, SYSTEM_LIMIT_NUMBER_OF_MESSAGES + 1, FIFO, &rejected,
                &rc);
  check(rc == INVALID_PARAM && rejected == -1,
        "invalid buffer dimensions changed output");
  CREATE_BUFFER(name, 1024, 2, FIFO, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "buffer storage exhaustion changed output");
  CREATE_BUFFER(name, sizeof(uint32_t), 2, FIFO, &buffer, &rc);
  check(rc == NO_ERROR, "create empty buffer");
  BUFFER_ID_TYPE found = -1;
  GET_BUFFER_ID(name, &found, &rc);
  check(rc == NO_ERROR && found == buffer, "created buffer lookup failed");
  BUFFER_NAME_TYPE missing = "missing";
  GET_BUFFER_ID(missing, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "unknown buffer changed output");
  BUFFER_NAME_TYPE late = "late";
  CREATE_BUFFER(late, 1024, 1, FIFO, &rejected, &rc);
  check(rc == INVALID_CONFIG && rejected == -1,
        "aggregate buffer exhaustion changed output");
  check(check_apex_buffer_capacity(), "512-slot buffer capacity or FIFO");
#ifdef POK_NEEDS_BUFFER_BLOCKING
  check(pok_sem_create(&completion_count, 0, 1, POK_QUEUEING_DISCIPLINE_FIFO) ==
                POK_ERRNO_OK &&
            pok_sem_create(&completion_lock, 1, 1,
                           POK_QUEUEING_DISCIPLINE_FIFO) == POK_ERRNO_OK,
        "create paired completion test semaphores");
#endif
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
