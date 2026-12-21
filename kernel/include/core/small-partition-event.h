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
#include <pok-small-event-abi.h>

static bool_t small_event_up[POK_CONFIG_NB_LOCKOBJECTS];
static bool_t small_event_created[POK_CONFIG_NB_LOCKOBJECTS];
static uint32_t small_event_waiting[POK_CONFIG_NB_THREADS];
static bool_t small_event_timed[POK_CONFIG_NB_THREADS];
static bool_t small_event_granted[POK_CONFIG_NB_THREADS];

static inline void pok_small_event_clear_wait(uint32_t tid) {
  small_event_waiting[tid] = 0;
  small_event_timed[tid] = FALSE;
  small_event_granted[tid] = FALSE;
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
  if (!small_event_waiting[tid] ||
      (pok_threads[tid].state != POK_STATE_WAITING &&
       pok_threads[tid].state != POK_STATE_LOCK &&
       pok_threads[tid].state != POK_STATE_SUSPENDED_EVENT))
    return POK_ERRNO_MODE;

  pok_small_event_clear_wait(tid);
  pok_sched_stop_thread(tid);
  return POK_ERRNO_OK;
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
  if (!small_event_waiting[tid])
    return POK_ERRNO_MODE;

  pok_thread_t *thread = &pok_threads[tid];
  if (thread->period != 0 && thread->period != INFINITE_TIME_VALUE)
    return POK_ERRNO_MODE;
  if (!resume) {
    if (thread->state == POK_STATE_SUSPENDED_EVENT)
      return POK_ERRNO_READY;
    if (thread->state != POK_STATE_WAITING && thread->state != POK_STATE_LOCK)
      return POK_ERRNO_MODE;
    thread->state = POK_STATE_SUSPENDED_EVENT;
    return POK_ERRNO_OK;
  }
  if (thread->state != POK_STATE_SUSPENDED_EVENT)
    return POK_ERRNO_READY;
  if (small_event_granted[tid] ||
      (small_event_timed[tid] && POK_GETTICK() >= thread->wakeup_time))
    pok_sched_unlock_thread(tid);
  else
    thread->state = small_event_timed[tid] ? POK_STATE_WAITING : POK_STATE_LOCK;
  return POK_ERRNO_OK;
}

extern pok_lockobj_t pok_partitions_lockobjs[POK_CONFIG_NB_LOCKOBJECTS + 1];

static inline void pok_small_event_restart(uint8_t pid) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return;
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    pok_small_event_clear_wait(t);
  for (uint32_t id = part->lockobj_index_low; id < part->lockobj_index_high;
       ++id) {
    if (small_event_created[id]) {
      memset(&pok_partitions_lockobjs[id], 0,
             sizeof(pok_partitions_lockobjs[id]));
      small_event_created[id] = FALSE;
      small_event_up[id] = FALSE;
    }
  }
}

static inline bool_t pok_small_event_take_grant(uint32_t tid) {
  const bool_t granted = small_event_granted[tid];
  pok_small_event_clear_wait(tid);
  return granted;
}

static inline pok_ret_t pok_small_event_create(uint8_t pid, uint32_t arity,
                                               uint32_t out, uint32_t in,
                                               uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t base = part->base_addr + region_size;
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || in % _Alignof(pok_lockobj_attr_t) ||
      !pok_small_worker_output(base, region_size, out,
                               sizeof(pok_lockobj_id_t)) ||
      !pok_small_worker_output(base, region_size, in,
                               sizeof(pok_lockobj_attr_t)))
    return POK_ERRNO_EINVAL;

  pok_lockobj_attr_t requested;
  memcpy(&requested, (const void *)in, sizeof(requested));
  if (requested.kind != POK_LOCKOBJ_KIND_EVENT ||
      requested.locking_policy != POK_LOCKOBJ_POLICY_STANDARD)
    return POK_ERRNO_EINVAL;

  const pok_lockobj_attr_t attr = {
      .kind = POK_LOCKOBJ_KIND_EVENT,
      .locking_policy = POK_LOCKOBJ_POLICY_STANDARD,
  };
  pok_lockobj_id_t id;
  const pok_ret_t result = pok_lockobj_partition_create(&id, &attr);
  if (result == POK_ERRNO_OK) {
    small_event_up[id] = FALSE;
    small_event_created[id] = TRUE;
    *(pok_lockobj_id_t *)out = id;
  }
  return result;
}
static inline pok_ret_t pok_small_event_state(uint8_t pid, uint32_t arity,
                                              uint32_t id, uint32_t op) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || id >= POK_CONFIG_NB_LOCKOBJECTS ||
      id < part->lockobj_index_low || id >= part->lockobj_index_high)
    return POK_ERRNO_EINVAL;

  if (!small_event_created[id])
    return POK_ERRNO_EINVAL;

  switch (op) {
  case POK_SMALL_EVENT_POLL:
    return small_event_up[id] ? POK_ERRNO_OK : POK_ERRNO_UNAVAILABLE;
  case POK_SMALL_EVENT_SET:
    small_event_up[id] = TRUE;
    for (uint32_t t = part->thread_index_low; t < part->thread_index_high;
         ++t) {
      if (small_event_waiting[t] == id + 1 &&
          pok_threads[t].state == POK_STATE_SUSPENDED_EVENT &&
          (!small_event_timed[t] ||
           POK_GETTICK() < pok_threads[t].wakeup_time)) {
        small_event_granted[t] = TRUE;
        continue;
      }
      if (small_event_waiting[t] == id + 1 &&
          (pok_threads[t].state == POK_STATE_LOCK ||
           (pok_threads[t].state == POK_STATE_WAITING &&
            POK_GETTICK() < pok_threads[t].wakeup_time))) {
        small_event_granted[t] = TRUE;
        pok_sched_unlock_thread(t);
      }
    }
    return POK_ERRNO_OK;
  case POK_SMALL_EVENT_RESET:
    small_event_up[id] = FALSE;
    return POK_ERRNO_OK;
  default:
    return POK_ERRNO_EINVAL;
  }
}
static inline bool_t small_event_waiter_is_queued(uint32_t t, uint32_t id,
                                                  uint64_t now) {
  const pok_thread_t *thread = &pok_threads[t];
  return small_event_waiting[t] == id + 1 && !small_event_granted[t] &&
         (thread->state == POK_STATE_LOCK ||
          thread->state == POK_STATE_WAITING ||
          thread->state == POK_STATE_SUSPENDED_EVENT) &&
         (!small_event_timed[t] || thread->wakeup_time > now);
}

static inline uint32_t small_event_count(const pok_partition_t *part,
                                         uint32_t id) {
  uint32_t count = 0;
  const uint64_t now = POK_GETTICK();
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    if (small_event_waiter_is_queued(t, id, now))
      ++count;
  return count;
}

static inline pok_ret_t pok_small_event_status(uint8_t pid, uint32_t arity,
                                               uint32_t id, uint32_t output,
                                               uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const pok_ret_t state =
      pok_small_event_state(pid, arity, id, POK_SMALL_EVENT_POLL);
  if (state != POK_ERRNO_OK && state != POK_ERRNO_UNAVAILABLE)
    return state;
  if (!pok_small_worker_output(part->base_addr + region_size, region_size,
                               output, sizeof(pok_small_event_status_t)))
    return POK_ERRNO_EINVAL;
  const pok_small_event_status_t status = {
      .up = state == POK_ERRNO_OK, .count = small_event_count(part, id)};
  memcpy((void *)output, &status, sizeof(status));
  return POK_ERRNO_OK;
}

static inline pok_ret_t
pok_small_event_waiter_count(uint8_t pid, uint32_t arity, uint32_t id,
                             uint32_t output, uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const pok_ret_t state =
      pok_small_event_state(pid, arity, id, POK_SMALL_EVENT_POLL);
  if (state != POK_ERRNO_OK && state != POK_ERRNO_UNAVAILABLE)
    return state;
  if (!pok_small_worker_output(part->base_addr + region_size, region_size,
                               output, sizeof(uint32_t)))
    return POK_ERRNO_EINVAL;

  const uint32_t count = small_event_count(part, id);
  memcpy((void *)output, &count, sizeof(count));
  return POK_ERRNO_OK;
}

#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
static inline pok_ret_t
pok_small_blackboard_waiter_count(uint8_t pid, uint32_t arity, uint32_t event,
                                  uint32_t input, uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const pok_ret_t state =
      pok_small_event_state(pid, arity, event, POK_SMALL_EVENT_POLL);
  if (state != POK_ERRNO_OK && state != POK_ERRNO_UNAVAILABLE)
    return state;
  if (!(POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  pok_small_blackboard_waiters_t query;
  if (!pok_small_worker_output(part->base_addr + region_size, region_size,
                               input, sizeof(query)))
    return POK_ERRNO_EINVAL;
  memcpy(&query, (const void *)input, sizeof(query));
  const uint32_t id = query.copy_lock;
  if (id >= POK_CONFIG_NB_LOCKOBJECTS || id < part->lockobj_index_low ||
      id >= part->lockobj_index_high)
    return POK_ERRNO_EINVAL;
  const pok_lockobj_t *lock = &pok_partitions_lockobjs[id];
  if (!lock->initialized || lock->kind != POK_LOCKOBJ_KIND_SEMAPHORE)
    return POK_ERRNO_EINVAL;

  const uint64_t now = POK_GETTICK();
  query.count = 0;
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t) {
    const pok_thread_t *thread = &pok_threads[t];
    if (small_event_waiter_is_queued(t, event, now) ||
        (thread->apex_sem_wait == lock && !thread->apex_sem_granted &&
         (!thread->apex_sem_deadline || thread->apex_sem_deadline > now)))
      ++query.count;
  }
  memcpy((void *)input, &query, sizeof(query));
  return POK_ERRNO_OK;
}
#endif

static inline pok_ret_t pok_small_event_wait(uint8_t pid, uint32_t arity,
                                             uint32_t id, uint64_t ns) {
  const pok_ret_t state =
      pok_small_event_state(pid, arity, id, POK_SMALL_EVENT_POLL);
  uint64_t deadline = 0;
  if (ns && !pok_apex_time_add(POK_GETTICK(), ns, &deadline))
    return POK_ERRNO_EINVAL;
  if (state != POK_ERRNO_UNAVAILABLE)
    return state;
  if (!pok_apex_can_block())
    return POK_ERRNO_MODE;
  const uint32_t tid = POK_SCHED_CURRENT_THREAD;
  small_event_waiting[tid] = id + 1;
  small_event_timed[tid] = ns != 0;
  small_event_granted[tid] = FALSE;
  if (ns == 0)
    pok_sched_lock_current_thread();
  else
    pok_sched_lock_current_thread_timed(deadline);
  pok_sched_thread(TRUE);
  /* The selected thread may differ. The trap return restores the waiter
   * only when ready; the dispatch hook substitutes a successful grant. */
  return POK_ERRNO_TIMEOUT;
}
static inline pok_ret_t pok_small_event_wait_ns(uint8_t pid, uint32_t arity,
                                                uint32_t id, uint32_t input,
                                                uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  uint64_t delay;
  if (arity != 2 || !pok_small_worker_output(part->base_addr + region_size,
                                             region_size, input, sizeof(delay)))
    return POK_ERRNO_EINVAL;
  memcpy(&delay, (const void *)input, sizeof(delay));
  return pok_small_event_wait(pid, arity, id, delay);
}
#endif
#endif
