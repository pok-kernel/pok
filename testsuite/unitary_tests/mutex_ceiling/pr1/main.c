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

#include "../../apex-blackboard-read-check.h"
#include "../../apex-buffer-would-block-check.h"
#include <arinc653/event.h>
#include <arinc653/semaphore.h>
#include <arinc653/time.h>
#include <core/mutex.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <libc/stdio.h>

char *pok_arinc653_events_names[] = {"test-event"};
char *pok_arinc653_semaphores_names[] = {"test-sem"};
static EVENT_ID_TYPE event;
static SEMAPHORE_ID_TYPE sem;
char *pok_buffers_names[] = {"test-buffer"};
static BUFFER_ID_TYPE buffer;
char *pok_blackboards_names[] = {"test-board"};
static BLACKBOARD_ID_TYPE board;
static pok_mutex_id_t mutex, inner;
static uint32_t owner_id, waiter_id, witness_id;
static volatile unsigned int stage;

static void finish(void) {
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

#define CHECK(test)                                                            \
  do {                                                                         \
    if (!(test)) {                                                             \
      printf("[ceiling] failed at line %u\n", __LINE__);                       \
      finish();                                                                \
    }                                                                          \
  } while (0)

static unsigned int priority(uint32_t tid) {
  pok_thread_attr_t attr;
  CHECK(pok_thread_status(tid, &attr) == POK_ERRNO_OK);
  return attr.priority;
}

static volatile bool_t timed_owner_checked;

static void periodic_owner(void) {
  RETURN_CODE_TYPE rc;
  CHECK(pok_mutex_lock(mutex) == POK_ERRNO_OK);
  TIMED_WAIT(1000000, &rc);
  CHECK(rc == INVALID_MODE);
  TIMED_WAIT(0, &rc);
  CHECK(rc == INVALID_MODE);
  PERIODIC_WAIT(&rc);
  CHECK(rc == INVALID_MODE);
  WAIT_SEMAPHORE(sem, 0, &rc);
  CHECK(rc == NOT_AVAILABLE);
  WAIT_SEMAPHORE(sem, 1000000, &rc);
  CHECK(rc == INVALID_MODE);
  SIGNAL_SEMAPHORE(sem, &rc);
  CHECK(rc == NO_ERROR);
  WAIT_SEMAPHORE(sem, 1000000, &rc);
  CHECK(rc == NO_ERROR);

  WAIT_EVENT(event, 0, &rc);
  CHECK(rc == NOT_AVAILABLE);
  WAIT_EVENT(event, 1000000, &rc);
  CHECK(rc == INVALID_MODE);
  SET_EVENT(event, &rc);
  CHECK(rc == NO_ERROR);
  WAIT_EVENT(event, 1000000, &rc);
  CHECK(rc == NO_ERROR);
  CHECK(check_buffer_would_block(buffer));
  CHECK(apex_blackboard_check_ineligible_reader(board));
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_OK);
  timed_owner_checked = TRUE;
  pok_thread_stop_self();
}

static void owner(void) {
  CHECK(timed_owner_checked);
  CHECK(pok_mutex_trylock(mutex, 1000) == POK_ERRNO_EINVAL);
  CHECK(pok_mutex_lock(mutex) == POK_ERRNO_OK);
  CHECK(priority(owner_id) == 10);
  CHECK(pok_mutex_lock(mutex) == POK_ERRNO_EINVAL);
  CHECK(pok_mutex_lock(inner) == POK_ERRNO_OK);
  CHECK(priority(owner_id) == 12);
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_EINVAL);
  CHECK(pok_mutex_unlock(inner) == POK_ERRNO_OK);
  CHECK(priority(owner_id) == 10);

  /* Make the medium-priority witness ready. It must not preempt the
   * boosted holder, but must run as soon as the uncontended lock drops. */
  CHECK(pok_thread_delayed_start(witness_id, 0) == POK_ERRNO_OK);
  CHECK(stage == 0);
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_OK);
  CHECK(stage == 1 && priority(owner_id) == 1);

  CHECK(pok_mutex_lock(mutex) == POK_ERRNO_OK);
  CHECK(pok_thread_delayed_start(waiter_id, 0) == POK_ERRNO_OK);
  CHECK(stage == 1);
  /* Force contention for this test; generated protected calls do not
   * sleep. The owner still holds the lock when the waiter runs. */
  CHECK(pok_thread_sleep(5000) == POK_ERRNO_OK);
  CHECK(stage == 2 && priority(owner_id) == 10);
  /* The fixture uses native thread IDs; arg2 selects APEX SUSPEND. */
  CHECK(pok_syscall2(POK_SYSCALL_THREAD_SUSPEND_TARGET, waiter_id, 1) ==
        POK_ERRNO_MODE);
  stage = 3;
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_OK);
  CHECK(stage == 4 && priority(owner_id) == 1);
  printf(
      "[ceiling] boost, nesting, preemption, contended handoff and restoration "
      "OK\n");
  finish();
}

static void waiter(void) {
  CHECK(stage == 1 && priority(waiter_id) == 4);
  CHECK(pok_syscall2(POK_SYSCALL_THREAD_SUSPEND_TARGET, owner_id, 1) ==
        POK_ERRNO_MODE);
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_EINVAL);
  stage = 2;
  CHECK(pok_mutex_lock(mutex) == POK_ERRNO_OK);
  CHECK(stage == 3 && priority(waiter_id) == 10);
  stage = 4;
  CHECK(pok_mutex_unlock(mutex) == POK_ERRNO_OK);
  CHECK(priority(waiter_id) == 4);
  pok_thread_suspend();
}

static void witness(void) {
  CHECK(stage == 0 && priority(owner_id) == 1);
  stage = 1;
  pok_thread_suspend();
}

static void create(uint32_t *id, void (*entry)(void), uint8_t prio) {
  pok_thread_attr_t attr = {0};
  attr.priority = prio;
  attr.entry = entry;
  CHECK(pok_thread_create(id, &attr) == POK_ERRNO_OK);
}

int main(void) {
  CHECK(pok_mutex_create_ceiling(&mutex, 10) == POK_ERRNO_OK);
  CHECK(pok_mutex_create_ceiling(&inner, 12) == POK_ERRNO_OK);
  RETURN_CODE_TYPE rc;
  EVENT_NAME_TYPE event_name = "test-event";
  SEMAPHORE_NAME_TYPE sem_name = "test-sem";
  CREATE_EVENT(event_name, &event, &rc);
  CHECK(rc == NO_ERROR);
  CREATE_SEMAPHORE(sem_name, 0, 1, FIFO, &sem, &rc);
  CHECK(rc == NO_ERROR);
  BUFFER_NAME_TYPE buffer_name = "test-buffer";
  CREATE_BUFFER(buffer_name, 1, 1, FIFO, &buffer, &rc);
  CHECK(rc == NO_ERROR);
  BLACKBOARD_NAME_TYPE board_name = "test-board";
  CREATE_BLACKBOARD(board_name, 1, &board, &rc);
  CHECK(rc == NO_ERROR);
  create(&owner_id, owner, 1);
  create(&waiter_id, waiter, 4);
  create(&witness_id, witness, 6);
  uint32_t periodic_id;
  pok_thread_attr_t periodic = {
      .entry = periodic_owner, .priority = 2, .period = 100000000};
  CHECK(pok_thread_create(&periodic_id, &periodic) == POK_ERRNO_OK);
  CHECK(pok_thread_delayed_start(periodic_id, 0) == POK_ERRNO_OK);
  CHECK(pok_thread_delayed_start(owner_id, 0) == POK_ERRNO_OK);
  CHECK(pok_thread_delayed_start(waiter_id, 1000000) == POK_ERRNO_OK);
  CHECK(pok_thread_delayed_start(witness_id, 1000000) == POK_ERRNO_OK);
  CHECK(pok_partition_set_mode(POK_PARTITION_MODE_NORMAL) == POK_ERRNO_OK);
  return 0;
}
