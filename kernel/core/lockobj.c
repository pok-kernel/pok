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
 *                                      Copyright (c) 2007-2025 POK team
 */

/**
 * \file    core/lockobj.c
 * \brief   Provides functionnalities for locking functions (mutexes, semaphores
 * and so on) \author  Julien Delange
 *
 * This file contains the implementation code for mutexes, conditions and
 * semaphores. This is implemented in the same file since the functionnalities
 * does not differ so much.
 */

#if defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING) ||     \
    defined(POK_NEEDS_PORTS_SAMPLING)

#include <arch.h>
#include <assert.h>
#include <core/apex-blocking.h>
#include <core/apex-period-time.h>
#include <core/lockobj.h>
#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <core/time.h>
#include <errno.h>
#include <libc.h>
#include <types.h>

pok_lockobj_t pok_partitions_lockobjs[POK_CONFIG_NB_LOCKOBJECTS + 1];

/**
 * Init the array of lockobjects
 */
pok_ret_t pok_lockobj_init() {
#if POK_CONFIG_NB_LOCKOBJECTS > 0
  uint8_t i;

  uint32_t total_lockobjects;

  total_lockobjects = 0;

  for (i = 0; i < POK_CONFIG_NB_PARTITIONS; i++) {
    total_lockobjects = total_lockobjects + pok_partitions[i].nlockobjs;
  }

  if (total_lockobjects != POK_CONFIG_NB_LOCKOBJECTS) {
    pok_kernel_error(POK_ERROR_KIND_KERNEL_CONFIG);
  }

  for (i = 0; i < POK_CONFIG_NB_LOCKOBJECTS; i++) {
    pok_partitions_lockobjs[i].spin = 0;
    pok_partitions_lockobjs[i].current_value = 1;
    pok_partitions_lockobjs[i].initialized = FALSE;
  }
#endif
  return POK_ERRNO_OK;
}

pok_ret_t pok_lockobj_create(pok_lockobj_t *obj,
                             const pok_lockobj_attr_t *attr) {

  /* Check the policy of the lockobj */
  if ((attr->locking_policy != POK_LOCKOBJ_POLICY_STANDARD) &&
      (attr->locking_policy != POK_LOCKOBJ_POLICY_PIP) &&
      (attr->locking_policy != POK_LOCKOBJ_POLICY_PCP)) {
    return POK_ERRNO_LOCKOBJ_POLICY;
  }

  /* Check the kind of the locjobj, must have a declared kind
   * If not, of course, we reject the creation.
   */
  if ((attr->kind != POK_LOCKOBJ_KIND_MUTEX) &&
      (attr->kind != POK_LOCKOBJ_KIND_SEMAPHORE) &&
      (attr->kind != POK_LOCKOBJ_KIND_EVENT)) {
    return POK_ERRNO_LOCKOBJ_KIND;
  }

  if (attr->locking_policy == POK_LOCKOBJ_POLICY_PCP) {
#if defined(POK_NEEDS_LOCKOBJECTS) &&                                          \
    (defined(POK_NEEDS_SCHED_STATIC) || defined(POK_NEEDS_SCHED_FIFO))
    bool_t priority_scheduler = POK_CURRENT_PARTITION.sched == POK_SCHED_STATIC;
#ifdef POK_NEEDS_SCHED_FIFO
    priority_scheduler |= POK_CURRENT_PARTITION.sched == POK_SCHED_FIFO;
#endif
    if (attr->kind != POK_LOCKOBJ_KIND_MUTEX ||
        attr->queueing_policy != POK_QUEUEING_DISCIPLINE_FIFO ||
        POK_CONFIG_NB_PROCESSORS != 1 || !priority_scheduler)
      return POK_ERRNO_LOCKOBJ_POLICY;
    obj->priority_ceiling = attr->priority_ceiling;
#else
    return POK_ERRNO_LOCKOBJ_POLICY;
#endif
  }
  pok_lockobj_fifo_init(&obj->fifo);
  pok_lockobj_fifo_init(&obj->event_fifo);

  if (attr->kind == POK_LOCKOBJ_KIND_EVENT) {
    obj->queueing_policy = POK_QUEUEING_DISCIPLINE_PRIORITY;
  } else {
    obj->queueing_policy = attr->queueing_policy;
  }
  obj->locking_policy = attr->locking_policy;
  obj->kind = attr->kind;
  obj->apex_event_up = FALSE;
  obj->initialized = TRUE;

  if (attr->kind == POK_LOCKOBJ_KIND_SEMAPHORE) {
    obj->current_value = attr->initial_value;
    obj->max_value = attr->max_value;
  } else {
    obj->current_value = 1;
  }

  return POK_ERRNO_OK;
}

#ifdef POK_NEEDS_LOCKOBJECTS
#if POK_CONFIG_NB_PROCESSORS == 1
void pok_lockobj_restart_partition_ipc(uint8_t pid) {
  const pok_partition_t *part = &pok_partitions[pid];
  for (uint32_t id = part->lockobj_index_low; id < part->lockobj_index_high;
       ++id) {
    pok_lockobj_t *object = &pok_partitions_lockobjs[id];
    if (object->initialized && (object->kind == POK_LOCKOBJ_KIND_EVENT ||
                                object->kind == POK_LOCKOBJ_KIND_SEMAPHORE))
      memset(object, 0, sizeof(*object));
  }
}
#endif

pok_ret_t pok_lockobj_partition_create(pok_lockobj_id_t *id,
                                       const pok_lockobj_attr_t *attr) {
  uint8_t pid;
  uint8_t mid;
  pok_ret_t ret;
  uint8_t lower_bound = 0;
  uint8_t upper_bound = 0;
  bool_t found = FALSE;

  if ((POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_INIT_COLD) &&
      (POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_INIT_WARM)) {
    return POK_ERRNO_MODE;
  }

  pid = POK_SCHED_CURRENT_PARTITION;

  lower_bound = pok_partitions[pid].lockobj_index_low;
  upper_bound = pok_partitions[pid].lockobj_index_high;

  /*
   * Find a lockobject for the partition
   */
  mid = lower_bound;
  while (mid < upper_bound) {
    if (pok_partitions_lockobjs[mid].initialized == FALSE) {
      found = TRUE; /* Yeeepeee, we found a free lockobj for this partition */
      break;
    }
    mid++;
  }

  if (found == FALSE) {
    return POK_ERRNO_LOCKOBJ_UNAVAILABLE;
  }

  *id = mid;

  ret = pok_lockobj_create(&pok_partitions_lockobjs[mid], attr);

  if (ret != POK_ERRNO_OK) {
    return ret;
  }

  return POK_ERRNO_OK;
}
#endif

pok_ret_t pok_lockobj_apex_event_latch(pok_lockobj_t *obj,
                                       pok_lockobj_operation_t op) {
  SPIN_LOCK(obj->eventspin);
  pok_ret_t rc = POK_ERRNO_EINVAL;
  if (obj->initialized && obj->kind == POK_LOCKOBJ_KIND_EVENT) {
    switch (op) {
    case LOCKOBJ_OPERATION_EVENT_APEX_POLL:
      rc = obj->apex_event_up ? POK_ERRNO_OK : POK_ERRNO_UNAVAILABLE;
      break;
    case LOCKOBJ_OPERATION_EVENT_APEX_SET:
    case LOCKOBJ_OPERATION_EVENT_APEX_RESET:
      obj->apex_event_up = op == LOCKOBJ_OPERATION_EVENT_APEX_SET;
      rc = POK_ERRNO_OK;
      break;
    default:
      break;
    }
  }
  SPIN_UNLOCK(obj->eventspin);
  return rc;
}

static pok_ret_t event_wait(pok_lockobj_t *obj, uint64_t timeout, bool_t apex,
                            bool_t absolute, bool_t direct,
                            pok_queueing_discipline_t discipline) {
  SPIN_LOCK(obj->eventspin);

  if (obj->initialized == FALSE) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_LOCKOBJ_NOTREADY;
  }

  if (obj->kind != POK_LOCKOBJ_KIND_EVENT) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_EINVAL;
  }

  uint64_t deadline = 0;
  if (absolute) {
    deadline = timeout;
    if (deadline > 0x7fffffffffffffffULL) {
      SPIN_UNLOCK(obj->eventspin);
      return POK_ERRNO_EINVAL;
    }
  } else if (apex && timeout &&
             !pok_apex_time_add(POK_GETTICK(), timeout, &deadline)) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_EINVAL;
  }

  if (direct && obj->apex_event_up) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_OK;
  }
  if (apex && !pok_apex_can_block()) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_MODE;
  }
  if (absolute && deadline && POK_GETTICK() >= deadline) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_TIMEOUT;
  }

  if (!direct && pok_lockobj_unlock(obj, NULL)) {
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_UNAVAILABLE;
  }
#ifdef POK_NEEDS_ASSERT
  pok_ret_t ret = pok_lockobj_enqueue(&obj->event_fifo,
                                      POK_SCHED_CURRENT_THREAD, discipline);
  assert(!ret);
#else
  pok_lockobj_enqueue(&obj->event_fifo, POK_SCHED_CURRENT_THREAD, discipline);
#endif

  if (!apex && timeout)
    deadline = timeout + POK_GETTICK();

#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  if (apex) {
    POK_CURRENT_THREAD.apex_event_wait = obj;
    POK_CURRENT_THREAD.apex_event_deadline = deadline;
    POK_CURRENT_THREAD.apex_event_signaled = FALSE;
    POK_CURRENT_THREAD.apex_event_pending = TRUE;
  }
#else
  (void)apex;
#endif
  if (deadline > 0) {
    pok_sched_lock_current_thread_timed(deadline);
  } else {
    pok_sched_lock_current_thread();
  }

  SPIN_UNLOCK(obj->eventspin);
  pok_sched_thread(TRUE);

#ifdef POK_ARCH_SPARC
  /* The trap exit restores the elected thread, not this C continuation. */
  if (apex)
    return POK_ERRNO_OK;
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  if (direct)
    return POK_ERRNO_TIMEOUT; /* The saved-frame adapter supplies the result. */
#endif
  pok_ret_t ret_wait;
  /* Here, we come back after we wait*/
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  if (apex) {
    ret_wait = pok_lockobj_complete_apex_event_wait(POK_SCHED_CURRENT_THREAD);
  } else
#endif
      if ((deadline != 0) && (POK_GETTICK() >= deadline)) {
    ret_wait = POK_ERRNO_TIMEOUT;
    SPIN_LOCK(obj->eventspin);
    pok_lockobj_remove_thread(&obj->event_fifo, POK_SCHED_CURRENT_THREAD);
    SPIN_UNLOCK(obj->eventspin);
  } else {
    ret_wait = POK_ERRNO_OK;
  }

  if (direct)
    return ret_wait;
  pok_ret_t ret_lock = pok_lockobj_lock(obj, NULL);

  if (ret_lock != POK_ERRNO_OK)
    return ret_lock;
  else
    return ret_wait;
}

pok_ret_t pok_lockobj_eventwait(pok_lockobj_t *obj, uint64_t timeout) {
  return event_wait(obj, timeout, FALSE, FALSE, FALSE,
                    POK_QUEUEING_DISCIPLINE_PRIORITY);
}

pok_ret_t pok_lockobj_eventwait_apex(pok_lockobj_t *obj, uint64_t timeout) {
  return event_wait(obj, timeout, TRUE, FALSE, FALSE,
                    POK_QUEUEING_DISCIPLINE_PRIORITY);
}

pok_ret_t pok_lockobj_eventwait_direct(pok_lockobj_t *obj, uint64_t timeout) {
  return event_wait(obj, timeout, TRUE, FALSE, TRUE,
                    POK_QUEUEING_DISCIPLINE_PRIORITY);
}

#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_eventwait_framed_until(pok_lockobj_t *obj,
                                             uint64_t deadline) {
  return event_wait(obj, deadline, TRUE, TRUE, FALSE,
                    POK_QUEUEING_DISCIPLINE_FIFO);
}
#endif

typedef enum { EVENT_EXPIRED, EVENT_DEFERRED, EVENT_READY } event_wake_t;

/* The caller holds eventspin and has removed the waiter from the FIFO. */
static event_wake_t event_wake(pok_lockobj_t *obj, uint32_t id) {
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  pok_thread_t *thread = &pok_threads[id];
  if (thread->apex_event_wait == obj) {
    const bool_t expired = thread->apex_event_deadline &&
                           thread->apex_event_deadline <= POK_GETTICK();
    thread->apex_event_wait = NULL;
    thread->apex_event_signaled = !expired;
    const bool_t suspended = thread->state == POK_STATE_SUSPENDED_EVENT;
    if (suspended)
      thread->state = POK_STATE_SUSPENDED;
    if (expired)
      return EVENT_EXPIRED;
    if (suspended)
      return EVENT_DEFERRED;
  }
#else
  (void)obj;
#endif
  pok_sched_unlock_thread(id);
  return EVENT_READY;
}

#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
/* The caller serializes access with the single-core framed port operations.
 * Make the grant visible before marking this thread ready. */
void pok_lockobj_grant_framed(pok_lockobj_t *obj, uint32_t *grant,
                              pok_queueing_discipline_t discipline) {
  SPIN_LOCK(obj->eventspin);
  pok_lockobj_fifo_t *fifo = &obj->event_fifo;
  while (!pok_lockobj_fifo_is_empty(fifo)) {
    uint32_t id = pok_lockobj_get_head(fifo);
    if (discipline == POK_QUEUEING_DISCIPLINE_PRIORITY) {
      /* The ordered traversal supplies arrival rank instead of tickets. */
      uint32_t slot = fifo->head;
      uint32_t age = POK_CONFIG_NB_THREADS;
      uint32_t selected_age = age;
      do {
        const uint32_t candidate = fifo->buffer[slot];
        if (pok_threads[candidate].apex_event_wait == obj &&
            (pok_threads[id].apex_event_wait != obj ||
             pok_apex_framed_waiter_precedes(
                 TRUE, pok_threads[candidate].priority, age,
                 pok_threads[id].priority, selected_age))) {
          id = candidate;
          selected_age = age;
        }
        --age;
        slot = (slot + 1) % POK_CONFIG_NB_THREADS;
      } while (slot != fifo->last);
    }
    pok_lockobj_remove_thread(fifo, id);
    if (pok_threads[id].apex_event_wait != obj)
      continue;
    *grant = id + 1;
    pok_threads[id].apex_framed_grant = obj;
    if (event_wake(obj, id) != EVENT_EXPIRED)
      break;
    pok_threads[id].apex_framed_grant = NULL;
    *grant = 0;
  }
  SPIN_UNLOCK(obj->eventspin);
}
void pok_lockobj_forget_framed_wait(pok_lockobj_t *obj, uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  SPIN_LOCK(obj->eventspin);
  if (thread->apex_event_wait == obj) {
    pok_lockobj_remove_thread(&obj->event_fifo, id);
    thread->apex_event_wait = NULL;
    thread->apex_event_deadline = 0;
    thread->apex_event_signaled = FALSE;
#ifdef POK_ARCH_SPARC
    thread->apex_framed_queue_pending = FALSE;
#endif
  }
  SPIN_UNLOCK(obj->eventspin);
}
#endif

uint32_t pok_lockobj_event_waiter_count(pok_lockobj_t *obj) {
  SPIN_LOCK(obj->eventspin);
  const pok_lockobj_fifo_t *fifo = &obj->event_fifo;
  uint32_t count = 0;
  if (!fifo->is_empty) {
#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
    const uint64_t now = POK_GETTICK();
    uint32_t slot = fifo->head;
    do {
      const pok_thread_t *thread = &pok_threads[fifo->buffer[slot]];
      if (thread->apex_event_wait != obj || !thread->apex_event_deadline ||
          now < thread->apex_event_deadline)
        ++count;
      slot = (slot + 1) % POK_CONFIG_NB_THREADS;
    } while (slot != fifo->last);
#else
    if (fifo->last > fifo->head)
      count = fifo->last - fifo->head;
    else
      count = POK_CONFIG_NB_THREADS - fifo->head + fifo->last;
#endif
  }
  SPIN_UNLOCK(obj->eventspin);
  return count;
}

pok_ret_t pok_lockobj_eventsignal(pok_lockobj_t *obj) {
  SPIN_LOCK(obj->eventspin);
  while (!pok_lockobj_fifo_is_empty(&obj->event_fifo)) {
    const uint32_t id = pok_lockobj_get_head(&obj->event_fifo);
    pok_lockobj_dequeue(&obj->event_fifo);
    const event_wake_t wake = event_wake(obj, id);
    if (wake == EVENT_EXPIRED)
      continue;

    SPIN_UNLOCK(obj->eventspin);
    if (wake == EVENT_READY)
      pok_threads_schedule_one_proc(pok_threads[id].processor_affinity);
    return POK_ERRNO_OK;
  }
  SPIN_UNLOCK(obj->eventspin);
  return POK_ERRNO_NOTFOUND;
}

static bool_t event_grant_all(pok_lockobj_t *obj, bool_t latch) {
  uint32_t tmp;
  bool_t resched = FALSE;
  SPIN_LOCK(obj->eventspin);
  if (latch)
    obj->apex_event_up = TRUE;

  while (!pok_lockobj_fifo_is_empty(&obj->event_fifo)) {
    tmp = pok_lockobj_get_head(&obj->event_fifo);
    pok_lockobj_dequeue(&obj->event_fifo);
    if (event_wake(obj, tmp) == EVENT_READY)
      resched = TRUE;
  }

  SPIN_UNLOCK(obj->eventspin);
  return resched;
}

bool_t pok_lockobj_event_grant_all(pok_lockobj_t *obj) {
  return event_grant_all(obj, TRUE);
}

pok_ret_t pok_lockobj_eventbroadcast(pok_lockobj_t *obj) {
  if (event_grant_all(obj, FALSE))
    pok_threads_schedule_every_proc();
  return POK_ERRNO_OK;
}

#ifdef POK_NEEDS_LOCKOBJECTS
/* Called with the object spinlock held, before the owner can run. */
static void ceiling_acquire(pok_lockobj_t *obj, uint32_t tid) {
  pok_thread_t *thread = &pok_threads[tid];
  obj->owner = tid;
  obj->current_value = 0;
  obj->saved_priority = thread->priority;
  obj->previous_ceiling = thread->ceiling_top;
  thread->ceiling_top = obj;
  if (thread->priority < obj->priority_ceiling)
    thread->priority = obj->priority_ceiling;
}

static pok_ret_t ceiling_lock(pok_lockobj_t *obj,
                              const pok_lockobj_lockattr_t *attr) {
  uint32_t tid = POK_SCHED_CURRENT_THREAD;
  uint8_t unboosted = POK_CURRENT_THREAD.priority;
  for (const pok_lockobj_t *held = POK_CURRENT_THREAD.ceiling_top; held;
       held = held->previous_ceiling)
    unboosted = held->saved_priority;
  if ((attr && attr->timeout) || (!obj->current_value && obj->owner == tid) ||
      unboosted > obj->priority_ceiling) {
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_EINVAL;
  }

  if (obj->current_value) {
    ceiling_acquire(obj, tid);
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_OK;
  }

  /* Generated protected operations never block voluntarily or nest across
   * threads. Do not wait while holding another ceiling mutex. */
  if (POK_CURRENT_THREAD.ceiling_top) {
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_MODE;
  }

  pok_ret_t ret =
      pok_lockobj_enqueue(&obj->fifo, tid, POK_QUEUEING_DISCIPLINE_FIFO);
  if (ret != POK_ERRNO_OK) {
    SPIN_UNLOCK(obj->spin);
    return ret;
  }
  POK_CURRENT_THREAD.ceiling_wait = obj;
  do {
    pok_sched_lock_current_thread();
    SPIN_UNLOCK(obj->spin);
    pok_sched_thread(TRUE);
    SPIN_LOCK(obj->spin);
  } while (POK_CURRENT_THREAD.ceiling_wait);
  SPIN_UNLOCK(obj->spin);
  return POK_ERRNO_OK;
}

static pok_ret_t ceiling_unlock(pok_lockobj_t *obj) {
  if (POK_CURRENT_THREAD.ceiling_top != obj) {
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_EINVAL;
  }

  POK_CURRENT_THREAD.priority = obj->saved_priority;
  POK_CURRENT_THREAD.ceiling_top = obj->previous_ceiling;
  if (pok_lockobj_fifo_is_empty(&obj->fifo)) {
    obj->current_value = 1;
  } else {
    uint32_t next = pok_lockobj_get_head(&obj->fifo);
    pok_lockobj_dequeue(&obj->fifo);
    ceiling_acquire(obj, next);
    pok_threads[next].ceiling_wait = NULL;
    pok_sched_unlock_thread(next);
  }
  SPIN_UNLOCK(obj->spin);
  /* Dropping the ceiling can make another runnable thread eligible even
   * when nobody was waiting for this mutex. */
  pok_sched_thread(TRUE);
  return POK_ERRNO_OK;
}
#endif

pok_ret_t pok_lockobj_lock(pok_lockobj_t *obj,
                           const pok_lockobj_lockattr_t *attr) {
  if (obj->initialized == FALSE) {
    return POK_ERRNO_LOCKOBJ_NOTREADY;
  }
  SPIN_LOCK(obj->spin);
#ifdef POK_NEEDS_LOCKOBJECTS
  if (obj->locking_policy == POK_LOCKOBJ_POLICY_PCP)
    return ceiling_lock(obj, attr);
#endif

  const bool_t buffer_wait =
      attr && attr->operation == LOCKOBJ_OPERATION_SEM_WAIT_BUFFER;
  const bool_t buffer_poll =
      attr && attr->operation == LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER;
  const bool_t apex_wait =
      buffer_wait ||
      (attr && attr->operation == LOCKOBJ_OPERATION_SEM_WAIT_APEX);
  uint64_t deadline = 0;
  if (apex_wait && attr->timeout &&
      !pok_apex_time_add(POK_GETTICK(), attr->timeout, &deadline)) {
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_EINVAL;
  }

  if (obj->current_value > 0) {
    // Short path: object is available right now
    assert(pok_lockobj_fifo_is_empty(&obj->fifo));
    obj->current_value--;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    if (buffer_wait || buffer_poll)
      POK_CURRENT_THREAD.apex_buffer_reserved = obj;
    else if (POK_CURRENT_THREAD.apex_buffer_reserved &&
             POK_CURRENT_THREAD.apex_buffer_reserved != obj && attr &&
             (apex_wait || attr->operation == LOCKOBJ_OPERATION_SEM_TRYWAIT))
      POK_CURRENT_THREAD.apex_buffer_copy = obj;
#endif
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_OK;
  } else {
    if (buffer_poll ||
        (attr && attr->operation == LOCKOBJ_OPERATION_SEM_TRYWAIT)) {
      SPIN_UNLOCK(obj->spin);
      return POK_ERRNO_UNAVAILABLE;
    }
    if (apex_wait && !pok_apex_can_block()) {
      SPIN_UNLOCK(obj->spin);
      return POK_ERRNO_MODE;
    }
    if (!apex_wait && attr && attr->timeout)
      deadline = attr->timeout + POK_GETTICK();
    pok_lockobj_enqueue(&obj->fifo, POK_SCHED_CURRENT_THREAD,
                        obj->queueing_policy);
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    if (apex_wait) {
      POK_CURRENT_THREAD.apex_sem_wait = obj;
      POK_CURRENT_THREAD.apex_sem_deadline = deadline;
      POK_CURRENT_THREAD.apex_sem_granted = FALSE;
      POK_CURRENT_THREAD.apex_sem_buffer_wait = buffer_wait;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
      POK_CURRENT_THREAD.apex_sem_pending = TRUE;
#endif
    }
#endif
    if (deadline > 0)
      pok_sched_lock_current_thread_timed(deadline);
    else
      pok_sched_lock_current_thread();

    SPIN_UNLOCK(obj->spin);
    pok_sched_thread(TRUE);
#if (defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)) &&   \
    defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    /* The selected thread may differ from the syscall's original caller. */
    if (apex_wait)
      return POK_ERRNO_OK;
#endif
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    if (apex_wait)
      return pok_lockobj_complete_apex_sem_wait(POK_SCHED_CURRENT_THREAD);
#endif
    SPIN_LOCK(obj->spin);
    if ((deadline != 0) && (POK_GETTICK() >= deadline)) {
      pok_lockobj_remove_thread(&obj->fifo, POK_SCHED_CURRENT_THREAD);
      SPIN_UNLOCK(obj->spin);
      return POK_ERRNO_TIMEOUT;
    } else {
      SPIN_UNLOCK(obj->spin);
      return POK_ERRNO_OK;
    }
  }
}

static pok_ret_t lockobj_unlock(pok_lockobj_t *obj,
                                const pok_lockobj_lockattr_t *attr,
                                bool_t reschedule) {

  if (obj->initialized == FALSE) {
    return POK_ERRNO_LOCKOBJ_NOTREADY;
  }
  // Take the lock object internal lock
  SPIN_LOCK(obj->spin);
#ifdef POK_NEEDS_LOCKOBJECTS
  if (obj->locking_policy == POK_LOCKOBJ_POLICY_PCP)
    return ceiling_unlock(obj);
#endif

  /*
   * There exist three scenarios:
   *     - Scenario 1: some resources are available prior to the unlock
   *     - Scenario 2: no resources are available prior to the unlock and
   *                   no thread is waiting for the resource
   *     - Scenario 3: no resources are available prior to the unlock and
   *                   at least one thread is blocked waiting for a resource
   */

  if (obj->kind == POK_LOCKOBJ_KIND_SEMAPHORE && attr &&
      attr->operation == LOCKOBJ_OPERATION_SEM_SIGNAL &&
      obj->current_value == obj->max_value) {
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_READY;
  }

  if (obj->current_value) {
    /*
     * Scenario 1: some resources are available priori to the unlock.
     */

    // No thread should be blocked waiting for a resource since it would
    // have obtained it already.
    assert(pok_lockobj_fifo_is_empty(&obj->fifo));

    if (obj->kind == POK_LOCKOBJ_KIND_SEMAPHORE) {
      // If the lock object is a semaphore, increase the number of available
      // resources if it has not yet reached the maximum value.
      if (obj->current_value < obj->max_value) {
        obj->current_value++;
      }
    } else {
      // Otherwise the lock object is limited to one resource. We do not use
      // an assertion here because this is likely a user-code problem, not an
      // internal one.
#if POK_NEEDS_DEBUG
      printf("[KERNEL] [DEBUG] Try to unlock a lock which is already "
             "unlocked\n");
#endif
      obj->current_value = 1;
    }
    // Release the lock object internal lock and return
    SPIN_UNLOCK(obj->spin);
    return POK_ERRNO_OK;
    // End of scenario 1
  }

#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  /* A suspended waiter can expire without returning to its wait syscall. */
  while (!pok_lockobj_fifo_is_empty(&obj->fifo)) {
    pok_thread_t *waiter = &pok_threads[pok_lockobj_get_head(&obj->fifo)];
    if (waiter->apex_sem_wait != obj || !waiter->apex_sem_deadline ||
        waiter->apex_sem_deadline > POK_GETTICK())
      break;

    pok_lockobj_dequeue(&obj->fifo);
    waiter->apex_sem_wait = NULL;
    if (waiter->state == POK_STATE_SUSPENDED_SEM)
      waiter->state = POK_STATE_SUSPENDED;
  }
#endif

  if (pok_lockobj_fifo_is_empty(&obj->fifo)) {
    /*
     * Scenario 2: no resources are available prior to the unlock and
     * no thread is waiting for the resource.
     */

    // Increment the number of available resources (0 -> 1). This is
    // always a valid operation.
    obj->current_value = 1;

    // Release the lock object internal lock and return
    SPIN_UNLOCK(obj->spin);
    return 0;
    // End of scenario 2
  }

  /*
   * Scenario 3: no resources are available prior to the unlock and
   * at least one thread is blocked waiting for a resource.
   */

  // Select a thread to unblock and make it ready again since it
  // has now acquired a resource. The number of available resources
  // does not change.
  uint32_t to_unblock = pok_lockobj_get_head(&obj->fifo);
  pok_lockobj_dequeue(&obj->fifo);

#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  if (pok_threads[to_unblock].apex_sem_wait == obj) {
    if (pok_threads[to_unblock].apex_sem_buffer_wait)
      pok_threads[to_unblock].apex_buffer_reserved = obj;
    else {
      if (pok_threads[to_unblock].apex_buffer_reserved &&
          pok_threads[to_unblock].apex_buffer_reserved != obj)
        pok_threads[to_unblock].apex_buffer_copy = obj;
      pok_threads[to_unblock].apex_sem_wait = NULL;
    }
    pok_threads[to_unblock].apex_sem_granted = TRUE;
    if (pok_threads[to_unblock].state == POK_STATE_SUSPENDED_SEM) {
      pok_threads[to_unblock].state = POK_STATE_SUSPENDED;
      SPIN_UNLOCK(obj->spin);
      return POK_ERRNO_OK;
    }
  }
#endif
  pok_sched_unlock_thread(to_unblock);

  // Release the lock object internal lock, reschedule in case the unblocked
  // thread has a greater priority than the one running on the processor it
  // has an affinity with and return.
  SPIN_UNLOCK(obj->spin);
  if (reschedule && !IS_LOCK(obj->eventspin)) {
    pok_threads_schedule_one_proc(pok_threads[to_unblock].processor_affinity);
  }
  return POK_ERRNO_OK;
  // End of scenario 3
}

pok_ret_t pok_lockobj_unlock(pok_lockobj_t *obj,
                             const pok_lockobj_lockattr_t *attr) {
  return lockobj_unlock(obj, attr, TRUE);
}

#ifdef POK_NEEDS_LOCKOBJECTS
#if POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_complete_apex_sem_wait(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  pok_lockobj_t *obj = thread->apex_sem_wait;
  if (obj && !thread->apex_sem_granted) {
    SPIN_LOCK(obj->spin);
    pok_lockobj_remove_thread(&obj->fifo, id);
    SPIN_UNLOCK(obj->spin);
  }
  const pok_ret_t result =
      thread->apex_sem_granted ? POK_ERRNO_OK : POK_ERRNO_TIMEOUT;
  thread->apex_sem_wait = NULL;
  thread->apex_sem_deadline = 0;
  thread->apex_sem_granted = FALSE;
  thread->apex_sem_buffer_wait = FALSE;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
  thread->apex_sem_pending = FALSE;
#endif
  return result;
}

void pok_lockobj_stop_buffer_transfer(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  pok_lockobj_t *count = thread->apex_buffer_publication
                             ? thread->apex_buffer_publication
                             : thread->apex_buffer_reserved;
  pok_lockobj_t *copy = thread->apex_buffer_copy;
  if (thread->apex_buffer_ring && !thread->apex_buffer_publication)
    memcpy(thread->apex_buffer_ring, &thread->apex_buffer_snapshot,
           sizeof(thread->apex_buffer_snapshot));
  pok_sched_stop_thread(id);
  if (!count)
    return;
  thread->apex_sem_wait = NULL;
  thread->apex_sem_deadline = 0;
  thread->apex_sem_granted = FALSE;
  thread->apex_sem_buffer_wait = FALSE;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
  thread->apex_sem_pending = FALSE;
#endif

  const pok_lockobj_lockattr_t signal = {
      .operation = LOCKOBJ_OPERATION_SEM_SIGNAL,
  };
  lockobj_unlock(count, &signal, FALSE);
  if (copy)
    lockobj_unlock(copy, &signal, FALSE);
}

pok_ret_t pok_lockobj_cancel_apex_sem_wait(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  pok_lockobj_t *obj = thread->apex_sem_wait;
  if (!obj)
    return POK_ERRNO_MODE;

  SPIN_LOCK(obj->spin);
  const bool_t reclaim =
      thread->apex_sem_buffer_wait && thread->apex_sem_granted;
  const pok_ret_t ret =
      reclaim ? POK_ERRNO_OK : pok_lockobj_remove_thread(&obj->fifo, id);
  pok_lockobj_t *reserved = NULL;
  if (ret == POK_ERRNO_OK) {
    /* Canceling an ungranted second wait cannot have changed the ring.
     * The queued count grant itself is returned by the existing path. */
    reserved = thread->apex_buffer_reserved;
    thread->apex_buffer_reserved = NULL;
    thread->apex_sem_wait = NULL;
    thread->apex_sem_deadline = 0;
    thread->apex_sem_granted = FALSE;
    thread->apex_sem_buffer_wait = FALSE;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
    thread->apex_sem_pending = FALSE;
#endif
    pok_sched_stop_thread(id);
  }
  SPIN_UNLOCK(obj->spin);
  // The STOP caller must finish its syscall before dispatching a new owner.
  const pok_lockobj_lockattr_t signal = {
      .operation = LOCKOBJ_OPERATION_SEM_SIGNAL,
  };
  if (reclaim)
    lockobj_unlock(obj, &signal, FALSE);
  if (ret == POK_ERRNO_OK && reserved && reserved != obj)
    lockobj_unlock(reserved, &signal, FALSE);
  return ret;
}
#endif

#endif /* POK_NEEDS_LOCKOBJECTS */

#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_complete_apex_event_wait(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  pok_lockobj_t *obj = thread->apex_event_wait;
  if (obj) {
    SPIN_LOCK(obj->eventspin);
    pok_lockobj_remove_thread(&obj->event_fifo, id);
    SPIN_UNLOCK(obj->eventspin);
  }
  const pok_ret_t result =
      thread->apex_event_signaled ? POK_ERRNO_OK : POK_ERRNO_TIMEOUT;
  thread->apex_event_wait = NULL;
  thread->apex_event_deadline = 0;
  thread->apex_event_signaled = FALSE;
  thread->apex_event_pending = FALSE;
#ifdef POK_ARCH_SPARC
  thread->apex_framed_queue_pending = FALSE;
#endif
  return result;
}

pok_ret_t pok_lockobj_cancel_apex_event_wait(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_EVENT_MASK)
  if (!thread->apex_event_pending)
    return POK_ERRNO_MODE;
  /* Discard the result even if the event already removed the waiter. */
  pok_lockobj_complete_apex_event_wait(id);
  pok_sched_stop_thread(id);
  return POK_ERRNO_OK;
#else
  pok_lockobj_t *obj = thread->apex_event_wait;
  if (!obj)
    return POK_ERRNO_MODE;

  SPIN_LOCK(obj->eventspin);
  const pok_ret_t ret = pok_lockobj_remove_thread(&obj->event_fifo, id);
  if (ret == POK_ERRNO_OK) {
    thread->apex_event_wait = NULL;
    thread->apex_event_deadline = 0;
    thread->apex_event_signaled = FALSE;
    thread->apex_event_pending = FALSE;
    pok_sched_stop_thread(id);
  }
  SPIN_UNLOCK(obj->eventspin);
  return ret;
#endif
}
#endif

#ifdef POK_NEEDS_LOCKOBJECTS
pok_ret_t pok_lockobj_partition_wrapper(const pok_lockobj_id_t id,
                                        pok_lockobj_lockattr_t *attr) {
  /* First, we check that the locked object belongs to the partition
   * If not, we return an error
   */
  pok_ret_t ret;

  if (!attr)
    return POK_ERRNO_EINVAL;

  if (id < pok_partitions[POK_SCHED_CURRENT_PARTITION].lockobj_index_low) {
    return POK_ERRNO_EINVAL;
  }

  if (id >= pok_partitions[POK_SCHED_CURRENT_PARTITION].lockobj_index_high) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_partitions_lockobjs[id].kind != attr->obj_kind) {
    return POK_ERRNO_EINVAL;
  }

  switch (attr->operation) {
  case LOCKOBJ_OPERATION_SEM_STATUS:
  case LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT: {
    pok_lockobj_t *obj = &pok_partitions_lockobjs[id];
    const bool_t event = obj->kind == POK_LOCKOBJ_KIND_EVENT;
    const bool_t status = attr->operation == LOCKOBJ_OPERATION_SEM_STATUS;
    if (status && obj->kind != POK_LOCKOBJ_KIND_SEMAPHORE)
      return POK_ERRNO_EINVAL;
    if (!obj->initialized ||
        (!event && obj->kind != POK_LOCKOBJ_KIND_SEMAPHORE))
      return POK_ERRNO_EINVAL;
    pok_lockobj_fifo_t *fifo = event ? &obj->event_fifo : &obj->fifo;
    if (event)
      SPIN_LOCK(obj->eventspin);
    else
      SPIN_LOCK(obj->spin);
    uint32_t count = 0;
    const uint64_t now = POK_GETTICK();
    if (!pok_lockobj_fifo_is_empty(fifo)) {
      uint32_t slot = fifo->head;
      do {
        const pok_thread_t *thread = &pok_threads[fifo->buffer[slot]];
        uint64_t deadline = thread->wakeup_time;
#if POK_CONFIG_NB_PROCESSORS == 1
        if (event && thread->apex_event_wait == obj)
          deadline = thread->apex_event_deadline;
        else if (!event && thread->apex_sem_wait == obj)
          deadline = thread->apex_sem_deadline;
#endif
        if (deadline == 0 || deadline > now)
          ++count;
        slot = (slot + 1) % POK_CONFIG_NB_THREADS;
      } while (slot != fifo->last);
    }
    /* The status operation returns two 16-bit values and a 32-bit count. */
    const uint64_t snapshot = status ? ((uint64_t)count << 32) |
                                           ((uint32_t)obj->max_value << 16) |
                                           obj->current_value
                                     : count;
    if (event)
      SPIN_UNLOCK(obj->eventspin);
    else
      SPIN_UNLOCK(obj->spin);
    attr->timeout = snapshot;
    return POK_ERRNO_OK;
  }

  case LOCKOBJ_OPERATION_SEM_WAIT_BUFFER:
  case LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER:
  case LOCKOBJ_OPERATION_SEM_WAIT_APEX:
  case LOCKOBJ_OPERATION_SEM_TRYWAIT:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_SEMAPHORE)
      return POK_ERRNO_EINVAL;
    return pok_lockobj_lock(&pok_partitions_lockobjs[id], attr);

  case LOCKOBJ_OPERATION_LOCK:
    ret = pok_lockobj_lock(&pok_partitions_lockobjs[id], attr);
    return ret;

  case LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_SEMAPHORE)
      return POK_ERRNO_EINVAL;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    if (POK_CURRENT_THREAD.apex_buffer_copy != &pok_partitions_lockobjs[id] ||
        !POK_CURRENT_THREAD.apex_buffer_reserved ||
        POK_CURRENT_THREAD.apex_buffer_ring || !attr->timeout)
      return POK_ERRNO_EINVAL;
    POK_CURRENT_THREAD.apex_buffer_ring =
        (pok_buffer_ring_state_t *)(uint32_t)attr->timeout;
    memcpy(&POK_CURRENT_THREAD.apex_buffer_snapshot,
           POK_CURRENT_THREAD.apex_buffer_ring,
           sizeof(POK_CURRENT_THREAD.apex_buffer_snapshot));
#endif
    return POK_ERRNO_OK;

  case LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION:
  case LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER: {
    const uint64_t copy_id = attr->timeout;
    const pok_partition_t *part = &POK_CURRENT_PARTITION;
    if (attr->obj_kind != POK_LOCKOBJ_KIND_SEMAPHORE || copy_id == id ||
        copy_id < part->lockobj_index_low ||
        copy_id >= part->lockobj_index_high)
      return POK_ERRNO_EINVAL;
    pok_lockobj_t *published = &pok_partitions_lockobjs[id];
    pok_lockobj_t *copy = &pok_partitions_lockobjs[copy_id];
    if (!published->initialized || !copy->initialized ||
        copy->kind != POK_LOCKOBJ_KIND_SEMAPHORE || copy->max_value != 1)
      return POK_ERRNO_EINVAL;
    const pok_lockobj_lockattr_t signal = {
        .operation = LOCKOBJ_OPERATION_SEM_SIGNAL,
    };
#if POK_CONFIG_NB_PROCESSORS == 1
    if (published->current_value >= published->max_value || copy->current_value)
      return POK_ERRNO_READY;
    if (attr->operation == LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION) {
      if (!POK_CURRENT_THREAD.apex_buffer_ring ||
          POK_CURRENT_THREAD.apex_buffer_copy != copy)
        return POK_ERRNO_EINVAL;
      POK_CURRENT_THREAD.apex_buffer_ring = NULL;
      POK_CURRENT_THREAD.apex_buffer_reserved = NULL;
      POK_CURRENT_THREAD.apex_buffer_publication = published;
      return POK_ERRNO_OK;
    }
    POK_CURRENT_THREAD.apex_buffer_reserved = NULL;
    POK_CURRENT_THREAD.apex_buffer_publication = NULL;
    POK_CURRENT_THREAD.apex_buffer_copy = NULL;
    POK_CURRENT_THREAD.apex_buffer_ring = NULL;
    // Publish and unlock before any newly ready process can run.
    const pok_ret_t result = lockobj_unlock(published, &signal, FALSE);
    const pok_ret_t release = lockobj_unlock(copy, &signal, FALSE);
    pok_threads_schedule_one_proc(POK_CURRENT_THREAD.processor_affinity);
#else
    if (attr->operation == LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION)
      return POK_ERRNO_OK;
    const pok_ret_t result = pok_lockobj_unlock(published, &signal);
    const pok_ret_t release = pok_lockobj_unlock(copy, &signal);
#endif
    return result != POK_ERRNO_OK ? result : release;
  }

  case LOCKOBJ_OPERATION_SEM_SIGNAL:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_SEMAPHORE)
      return POK_ERRNO_EINVAL;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
    if (POK_CURRENT_THREAD.apex_buffer_reserved == &pok_partitions_lockobjs[id])
      POK_CURRENT_THREAD.apex_buffer_reserved = NULL;
#endif
    return pok_lockobj_unlock(&pok_partitions_lockobjs[id], attr);

  case LOCKOBJ_OPERATION_UNLOCK: {
    ret = pok_lockobj_unlock(&pok_partitions_lockobjs[id], attr);
    return ret;
  }

  case LOCKOBJ_OPERATION_EVENT_APEX_POLL:
  case LOCKOBJ_OPERATION_EVENT_APEX_RESET:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_EVENT)
      return POK_ERRNO_EINVAL;
    return pok_lockobj_apex_event_latch(&pok_partitions_lockobjs[id],
                                        attr->operation);

  case LOCKOBJ_OPERATION_EVENT_APEX_WAIT:
  case LOCKOBJ_OPERATION_EVENT_APEX_WAIT_UNTIL:
  case LOCKOBJ_OPERATION_EVENT_APEX_SET:
  case LOCKOBJ_OPERATION_EVENT_APEX_STATUS:
  case LOCKOBJ_OPERATION_BLACKBOARD_APEX_WAITERS: {
    pok_lockobj_t *obj = &pok_partitions_lockobjs[id];
    if (attr->obj_kind != POK_LOCKOBJ_KIND_EVENT || !obj->initialized)
      return POK_ERRNO_EINVAL;
    if (attr->operation == LOCKOBJ_OPERATION_EVENT_APEX_WAIT)
      return pok_lockobj_eventwait_direct(obj, attr->timeout);
    if (attr->operation == LOCKOBJ_OPERATION_EVENT_APEX_WAIT_UNTIL)
      return event_wait(obj, attr->timeout, TRUE, TRUE, TRUE,
                        POK_QUEUEING_DISCIPLINE_PRIORITY);
    if (attr->operation == LOCKOBJ_OPERATION_EVENT_APEX_SET) {
      if (pok_lockobj_event_grant_all(obj))
        pok_threads_schedule_every_proc();
      return POK_ERRNO_OK;
    }

    const bool_t blackboard =
        attr->operation == LOCKOBJ_OPERATION_BLACKBOARD_APEX_WAITERS;
    if (blackboard && attr->timeout != ~(uint64_t)0) {
#if POK_CONFIG_NB_PROCESSORS == 1
      const pok_partition_t *part = &POK_CURRENT_PARTITION;
      const uint64_t copy_id = attr->timeout;
      if (copy_id < part->lockobj_index_low ||
          copy_id >= part->lockobj_index_high)
        return POK_ERRNO_EINVAL;
      const pok_lockobj_t *copy = &pok_partitions_lockobjs[copy_id];
      if (!copy->initialized || copy->kind != POK_LOCKOBJ_KIND_SEMAPHORE)
        return POK_ERRNO_EINVAL;

      /* A single-core syscall observes both queues at the same tick. */
      const uint64_t now = POK_GETTICK();
      uint32_t count = 0;
      for (uint32_t t = part->thread_index_low; t < part->thread_index_high;
           ++t) {
        const pok_thread_t *thread = &pok_threads[t];
        if ((thread->apex_event_wait == obj &&
             (!thread->apex_event_deadline ||
              thread->apex_event_deadline > now)) ||
            (thread->apex_sem_wait == copy && !thread->apex_sem_granted &&
             (!thread->apex_sem_deadline || thread->apex_sem_deadline > now)))
          ++count;
      }
      attr->timeout = count;
      return POK_ERRNO_OK;
#else
      return POK_ERRNO_EINVAL;
#endif
    }

    SPIN_LOCK(obj->eventspin);
    const pok_lockobj_fifo_t *fifo = &obj->event_fifo;
    uint32_t count = 0;
    const uint64_t now = POK_GETTICK();
    if (!fifo->is_empty) {
      uint32_t slot = fifo->head;
      do {
        const pok_thread_t *thread = &pok_threads[fifo->buffer[slot]];
#if POK_CONFIG_NB_PROCESSORS == 1
        const uint64_t deadline = thread->apex_event_wait == obj
                                      ? thread->apex_event_deadline
                                      : thread->wakeup_time;
#else
        const uint64_t deadline = thread->wakeup_time;
#endif
        if (!deadline || deadline > now)
          ++count;
        slot = (slot + 1) % POK_CONFIG_NB_THREADS;
      } while (slot != fifo->last);
    }
    attr->timeout =
        blackboard ? count : ((uint64_t)count << 1) | obj->apex_event_up;
    SPIN_UNLOCK(obj->eventspin);
    return POK_ERRNO_OK;
  }

  case LOCKOBJ_OPERATION_EVENT_APEX_DEADLINE:
  case LOCKOBJ_OPERATION_EVENT_CHECK_APEX_TIMEOUT: {
    if (attr->obj_kind != POK_LOCKOBJ_KIND_EVENT ||
        !pok_partitions_lockobjs[id].initialized)
      return POK_ERRNO_EINVAL;
    uint64_t deadline = 0;
    if (attr->timeout &&
        !pok_apex_time_add(POK_GETTICK(), attr->timeout, &deadline))
      return POK_ERRNO_EINVAL;
    if (attr->operation == LOCKOBJ_OPERATION_EVENT_APEX_DEADLINE)
      attr->timeout = deadline;
    return POK_ERRNO_OK;
  }

  case LOCKOBJ_OPERATION_EVENT_WAIT_APEX_UNTIL:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_EVENT)
      return POK_ERRNO_EINVAL;
    return event_wait(&pok_partitions_lockobjs[id], attr->timeout, TRUE, TRUE,
                      FALSE, POK_QUEUEING_DISCIPLINE_PRIORITY);

  case LOCKOBJ_OPERATION_EVENT_WAIT_APEX:
    if (attr->obj_kind != POK_LOCKOBJ_KIND_EVENT)
      return POK_ERRNO_EINVAL;
    return pok_lockobj_eventwait_apex(&pok_partitions_lockobjs[id],
                                      attr->timeout);

  case LOCKOBJ_OPERATION_WAIT: {
    ret = pok_lockobj_eventwait(&pok_partitions_lockobjs[id], attr->timeout);
    return ret;
  }

  case LOCKOBJ_OPERATION_SIGNAL: {
    ret = pok_lockobj_eventsignal(&pok_partitions_lockobjs[id]);
    return ret;
  }

  case LOCKOBJ_OPERATION_BROADCAST: {
    ret = pok_lockobj_eventbroadcast(&pok_partitions_lockobjs[id]);
    return ret;
  }

  default:
    return POK_ERRNO_EINVAL;
  }
}
#endif

void pok_lockobj_fifo_init(pok_lockobj_fifo_t *fifo) {
  fifo->head = fifo->last = 0;
  fifo->is_empty = TRUE;
}
uint32_t pok_lockobj_get_head(pok_lockobj_fifo_t *fifo) {
  return fifo->buffer[fifo->head];
}
pok_ret_t pok_lockobj_enqueue(pok_lockobj_fifo_t *fifo, uint32_t thread,
                              pok_queueing_discipline_t queueing_discipline) {
  if (queueing_discipline == POK_QUEUEING_DISCIPLINE_FIFO) {
    if (!fifo->is_empty && fifo->last == fifo->head)
      return POK_ERRNO_FULL;
    fifo->buffer[fifo->last] = thread;
    fifo->last = (fifo->last + 1) % POK_CONFIG_NB_THREADS;
    fifo->is_empty = FALSE;
    return POK_ERRNO_OK;
  } else if (queueing_discipline == POK_QUEUEING_DISCIPLINE_PRIORITY) {
    uint32_t i = fifo->head;
    while ((i != fifo->last) && (pok_threads[thread].priority <=
                                 pok_threads[fifo->buffer[i]].priority)) {
      i = (i + 1) % POK_CONFIG_NB_THREADS;
    }
    for (uint32_t j = fifo->last; j != i;
         j = (j ? (j - 1) : (POK_CONFIG_NB_THREADS - 1))) {
      fifo->buffer[j] = fifo->buffer[j ? (j - 1) : (POK_CONFIG_NB_THREADS - 1)];
    }
    fifo->buffer[i] = thread;
    fifo->is_empty = FALSE;
    fifo->last = (fifo->last + 1) % POK_CONFIG_NB_THREADS;
    return POK_ERRNO_OK;

  } else {
#if POK_NEEDS_DEBUG
    printf("Wrong policy\n");
#endif
    return POK_ERRNO_PARAM;
  }
}
pok_ret_t pok_lockobj_dequeue(pok_lockobj_fifo_t *fifo) {
  if (fifo->is_empty)
    return POK_ERRNO_EMPTY;
  fifo->head = (fifo->head + 1) % POK_CONFIG_NB_THREADS;
  if (fifo->last == fifo->head)
    fifo->is_empty = TRUE;
  return POK_ERRNO_OK;
}

bool_t pok_lockobj_fifo_is_empty(pok_lockobj_fifo_t *fifo) {
  return fifo->is_empty;
}

pok_ret_t pok_lockobj_remove_thread(pok_lockobj_fifo_t *fifo, uint32_t thread) {
  if (fifo->is_empty)
    return POK_ERRNO_NOTFOUND;
  uint32_t tmp = POK_CONFIG_NB_THREADS;
  uint32_t i = fifo->head;
  do {
    if (fifo->buffer[i] == thread) {
      tmp = i;
      break;
    }
    i = (i + 1) % POK_CONFIG_NB_THREADS;
  } while (i != fifo->last);
  if (tmp == POK_CONFIG_NB_THREADS)
    return POK_ERRNO_NOTFOUND;
  fifo->last = (fifo->last ? (fifo->last - 1) : (POK_CONFIG_NB_THREADS - 1));
  while (tmp != fifo->last) {
    fifo->buffer[tmp] = fifo->buffer[(tmp + 1) % POK_CONFIG_NB_THREADS];
    tmp = (tmp + 1) % POK_CONFIG_NB_THREADS;
  }
  if (fifo->last == fifo->head)
    fifo->is_empty = TRUE;
  return POK_ERRNO_OK;
}

#endif
