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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_CORE_SMALL_PARTITION_EVENT_H
#define POK_CORE_SMALL_PARTITION_EVENT_H

#ifdef POK_CONFIG_SMALL_EVENT_MASK
#include <core/apex-blocking.h>
#include <core/apex-period-time.h>
#include <core/lockobj.h>
#include <core/sched.h>
#include <core/small-partition-worker.h>
#include <core/time.h>
#include <errno.h>

static inline void pok_small_event_clear_wait(uint32_t tid) {
  pok_thread_t *thread = &pok_threads[tid];
  thread->apex_event_wait = NULL;
  thread->apex_event_deadline = 0;
  thread->apex_event_signaled = FALSE;
  thread->apex_event_pending = FALSE;
}

static inline pok_ret_t pok_small_event_stop_peer(uint8_t pid, uint32_t arity,
                                                  uint32_t tid, uint32_t op) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || op != 1 || tid < part->thread_index_low ||
      tid - part->thread_index_low >= part->thread_index ||
      tid == POK_SCHED_CURRENT_THREAD || tid == part->thread_main ||
      tid == part->thread_error)
    return POK_ERRNO_PARAM;
  if (pok_threads[tid].state == POK_STATE_STOPPED)
    return POK_ERRNO_READY;
  return pok_threads[tid].apex_event_pending
             ? pok_lockobj_cancel_apex_event_wait(tid)
             : POK_ERRNO_MODE;
}

static inline pok_ret_t
pok_small_event_suspend_resume(uint8_t pid, uint32_t arity, uint32_t tid,
                               uint32_t op, bool_t resume) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || op != 1 || tid < part->thread_index_low ||
      tid - part->thread_index_low >= part->thread_index ||
      tid == POK_SCHED_CURRENT_THREAD || tid == part->thread_main ||
      tid == part->thread_error)
    return POK_ERRNO_PARAM;
  pok_thread_t *thread = &pok_threads[tid];
  if (!thread->apex_event_pending)
    return POK_ERRNO_MODE;
  if (resume) {
    if (thread->period != 0 && thread->period != INFINITE_TIME_VALUE)
      return POK_ERRNO_MODE;
    if (thread->state == POK_STATE_SUSPENDED ||
        (thread->state == POK_STATE_SUSPENDED_EVENT &&
         thread->apex_event_deadline &&
         POK_GETTICK() >= thread->apex_event_deadline)) {
      /* Dispatch saves the caller's frame before scheduling. */
      pok_sched_unlock_thread(tid);
      return POK_ERRNO_OK;
    }
  }
  return resume ? pok_thread_resume_apex(tid) : pok_thread_suspend_apex(tid);
}

extern pok_lockobj_t pok_partitions_lockobjs[POK_CONFIG_NB_LOCKOBJECTS + 1];

static inline void pok_small_event_restart(uint8_t pid) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return;
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    pok_small_event_clear_wait(t);
}

#endif
#endif
