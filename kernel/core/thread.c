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
 * \file    core/thread.c
 * \author  Julien Delange
 * \date    2008-2009
 * \brief   Thread management in kernel
 */

#include <types.h>

#include <arch.h>
#include <assert.h>
#include <core/apex-period-time.h>
#include <core/debug.h>
#include <core/error.h>
#include <core/lockobj.h>
#include <core/multiprocessing.h>
#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <core/time.h>

#include <core/instrumentation.h>

/**
 * We declare an array of threads. The amount of threads
 * is fixed by the software developper and we add two theads
 *    - one for the kernel thread (this code)
 *    - one for the idle task
 */
pok_thread_t pok_threads[POK_CONFIG_NB_THREADS];

extern uint64_t partition_processor_affinity[];

extern pok_partition_t pok_partitions[POK_CONFIG_NB_PARTITIONS];

#ifdef POK_NEEDS_SCHED_RMS

/**
 * This part of the code sort the threads according to their
 * periods. This part is dedicated to the RMS scheduling algorithm.
 */
void pok_thread_insert_sort(uint16_t index_low, uint16_t index_high) {
  uint32_t i = index_high, j = 0;
  pok_thread_t val;

  val = pok_threads[i];
  j = i - 1;
  while (j >= index_low && pok_threads[j].period > val.period) {
    pok_threads[j + 1] = pok_threads[j];
    j--;
  }
  pok_threads[j + 1] = val;
}
#endif

void pok_idle_thread_init() {

  for (int i = 0; i < POK_CONFIG_NB_PROCESSORS; i++) {

    pok_threads[IDLE_THREAD - i].period = INFINITE_TIME_VALUE;
    pok_threads[IDLE_THREAD - i].deadline = 0;
    pok_threads[IDLE_THREAD - i].time_capacity = INFINITE_TIME_VALUE;
    pok_threads[IDLE_THREAD - i].next_activation = 0;
    pok_threads[IDLE_THREAD - i].remaining_time_capacity = INFINITE_TIME_VALUE;
    pok_threads[IDLE_THREAD - i].wakeup_time = 0;
    pok_threads[IDLE_THREAD - i].entry = pok_arch_idle;
    pok_threads[IDLE_THREAD - i].processor_affinity = i;
    pok_threads[IDLE_THREAD - i].base_priority = pok_sched_get_priority_min(0);
    pok_threads[IDLE_THREAD - i].state = POK_STATE_RUNNABLE;

    pok_threads[IDLE_THREAD - i].sp = pok_context_create(
        IDLE_THREAD - i, IDLE_STACK_SIZE, (uint32_t)pok_arch_idle);
  }
}

/**
 * Initialize threads array, put their default values
 * and so on
 */
void pok_thread_init(void) {
  uint32_t i;

  uint32_t total_threads;
  uint8_t j;

  total_threads = 0;

  for (j = 0; j < POK_CONFIG_NB_PARTITIONS; j++) {
    total_threads = total_threads + pok_partitions[j].nthreads;
  }

  if (total_threads != (POK_CONFIG_NB_THREADS - 1 - POK_CONFIG_NB_PROCESSORS)) {
#ifdef POK_NEEDS_DEBUG
    printf("Error in configuration, bad number of threads\n");
#endif
    pok_kernel_error(POK_ERROR_KIND_KERNEL_CONFIG);
  }
  for (i = 0; i < POK_CONFIG_NB_THREADS; ++i) {
    pok_threads[i].period = INFINITE_TIME_VALUE;
    pok_threads[i].deadline = 0;
    pok_threads[i].time_capacity = INFINITE_TIME_VALUE;
    pok_threads[i].remaining_time_capacity = INFINITE_TIME_VALUE;
    pok_threads[i].next_activation = 0;
    pok_threads[i].wakeup_time = 0;
    pok_threads[i].state = POK_STATE_STOPPED;
    pok_threads[i].processor_affinity = 0;
  }
  pok_idle_thread_init();
}

/**
 * Create a thread inside a partition
 * Return POK_ERRNO_OK if no error.
 * Return POK_ERRNO_TOOMANY if the partition cannot contain
 * more threads.
 */
pok_ret_t pok_partition_thread_create(uint32_t *thread_id,
                                      const pok_thread_attr_t *attr,
                                      const uint8_t partition_id) {
  uint32_t stack_vaddr;
  /**
   * We can create a thread only if the partition is in INIT mode
   */
  if ((pok_partitions[partition_id].mode != POK_PARTITION_MODE_INIT_COLD) &&
      (pok_partitions[partition_id].mode != POK_PARTITION_MODE_INIT_WARM)) {
    return POK_ERRNO_MODE;
  }

  // TODO: this looks suspicious
  uint32_t id = pok_partitions[partition_id].thread_index_low +
                pok_partitions[partition_id].thread_index;
  if (id >= pok_partitions[partition_id].thread_index_high) {
    POK_ERROR_CURRENT_PARTITION(POK_ERROR_KIND_PARTITION_CONFIGURATION);
    return POK_ERRNO_TOOMANY;
  }

  pok_partitions[partition_id].thread_index =
      pok_partitions[partition_id].thread_index + 1;
  assert(id >= pok_partitions[partition_id].thread_index_low);
  assert(id < pok_partitions[partition_id].thread_index_high);

  if ((attr->priority <=
       pok_sched_get_priority_max(pok_partitions[partition_id].sched)) &&
      (attr->priority >=
       pok_sched_get_priority_min(pok_partitions[partition_id].sched))) {
    pok_threads[id].priority = attr->priority;
    pok_threads[id].base_priority = attr->priority;
  }

  if (attr->period > 0) {
    pok_threads[id].period = attr->period;
    pok_threads[id].next_activation = attr->period;
  }

  if (attr->deadline > 0) {
    pok_threads[id].deadline = attr->deadline;
  }

  if (attr->time_capacity > 0) {
    pok_threads[id].time_capacity = attr->time_capacity;
    pok_threads[id].remaining_time_capacity = attr->time_capacity;
  } else {
    pok_threads[id].remaining_time_capacity = POK_THREAD_DEFAULT_TIME_CAPACITY;
    pok_threads[id].time_capacity = POK_THREAD_DEFAULT_TIME_CAPACITY;
  }

  pok_threads[id].processor_affinity =
      get_proc_real_id(partition_id, attr->processor_affinity);

  assert(multiprocessing_system
             ? pok_threads[id].processor_affinity < multiprocessing_system
             : pok_threads[id].processor_affinity == 0);
  assert((1 << pok_threads[id].processor_affinity) &
         partition_processor_affinity[partition_id]);
  assert(
      (pok_partitions[partition_id].thread_main_entry == (uint32_t)attr->entry)
          ? pok_threads[id].processor_affinity ==
                pok_partitions[partition_id].thread_main_proc
          : 1);

  stack_vaddr = pok_thread_stack_addr(
      partition_id, pok_partitions[partition_id].thread_index);

  pok_threads[id].partition = partition_id;
  pok_sched_unlock_thread(id);
  pok_threads[id].wakeup_time = 0;
  pok_threads[id].timer_sleep = FALSE;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  pok_threads[id].apex_sem_wait = NULL;
  pok_threads[id].apex_buffer_reserved = NULL;
  pok_threads[id].apex_buffer_copy = NULL;
  pok_threads[id].apex_buffer_publication = NULL;
  pok_threads[id].apex_buffer_ring = NULL;
  pok_threads[id].apex_sem_deadline = 0;
  pok_threads[id].apex_sem_granted = FALSE;
  pok_threads[id].apex_sem_buffer_wait = FALSE;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
  pok_threads[id].apex_sem_pending = FALSE;
#endif
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  pok_threads[id].apex_event_wait = NULL;
  pok_threads[id].apex_event_deadline = 0;
  pok_threads[id].apex_event_signaled = FALSE;
#ifdef POK_NEEDS_PORTS_QUEUEING
  pok_threads[id].apex_framed_grant = NULL;
#endif

#ifdef POK_ARCH_SPARC
  pok_threads[id].apex_event_pending = FALSE;
  pok_threads[id].apex_framed_queue_pending = FALSE;
#endif
#endif
  pok_threads[id].sp = pok_space_context_create(
      partition_id, (uint32_t)attr->entry, pok_threads[id].processor_affinity,
      stack_vaddr, 0xdead, 0xbeaf);
  /*
   *  FIXME : current debug session about exceptions-handled
  printf ("thread sp=0x%x\n", pok_threads[id].sp);
  printf ("thread stack vaddr=0x%x\n", stack_vaddr);
  */
  pok_threads[id].entry = attr->entry;
  pok_threads[id].init_stack_addr = stack_vaddr;
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_NEEDS_SMALL_APEX_WORKER) ||                                    \
    defined(POK_CONFIG_SMALL_APEX_HANDLER_MASK)
  pok_threads[id].initial_context = pok_threads[id].sp;
#endif
  *thread_id = id;

#ifdef POK_NEEDS_SCHED_RMS
  if ((pok_partitions[partition_id].sched == POK_SCHED_RMS) &&
      (id > pok_partitions[partition_id].thread_index_low)) {
    pok_thread_insert_sort(pok_partitions[partition_id].thread_index_low + 1,
                           id);
  }
#endif

#ifdef POK_NEEDS_INSTRUMENTATION
  pok_instrumentation_task_archi(id);
#endif

  return POK_ERRNO_OK;
}

/**
 * Start a thread, giving its entry call with \a entry
 * and its identifier with \a id
 */
void pok_thread_start(void (*entry)(), unsigned int id) {
  (void)id;
  entry();
}

#ifdef POK_NEEDS_THREAD_SLEEP
pok_ret_t pok_thread_sleep(uint32_t us) {
  return pok_thread_sleep_at(POK_GETTICK() + (uint64_t)us * 1000);
}

pok_ret_t pok_thread_sleep_at(uint64_t mytime) {
  POK_CURRENT_THREAD.timer_sleep = TRUE;
  pok_sched_lock_current_thread_timed(mytime);
  pok_sched_thread(TRUE);
  POK_CURRENT_THREAD.timer_sleep = FALSE;
  return POK_ERRNO_OK;
}
#endif

#ifdef POK_NEEDS_THREAD_SLEEP_UNTIL
pok_ret_t pok_thread_sleep_until(uint32_t us) {
  POK_CURRENT_THREAD.timer_sleep = TRUE;
  pok_sched_lock_current_thread_timed(((uint64_t)us) * 1000);
  pok_sched_thread(TRUE);
  POK_CURRENT_THREAD.timer_sleep = FALSE;
  return POK_ERRNO_OK;
}
#endif

pok_ret_t pok_thread_suspend(void) {
  pok_sched_stop_self();
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_restart(const uint32_t tid) {
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[tid].ceiling_top || pok_threads[tid].ceiling_wait)
    return POK_ERRNO_MODE;
#endif

  /**
   * Reinit timing values
   */

  pok_threads[tid].remaining_time_capacity = pok_threads[tid].time_capacity;
  pok_threads[tid].state = POK_STATE_WAIT_NEXT_ACTIVATION;
  pok_threads[tid].wakeup_time = 0;

  /**
   * Newer solution for later improvements.
   *
   pok_space_context_restart (pok_threads[tid].sp, (uint32_t)
   pok_threads[tid].entry, pok_threads[tid].init_stack_addr);
   *
   */

  /**
   * At this time, we build a new context for the thread.
   * It is not the best solution but it works at this time
   */
  pok_threads[tid].sp = pok_space_context_create(
      pok_threads[tid].partition, (uint32_t)pok_threads[tid].entry,
      pok_threads[tid].processor_affinity, pok_threads[tid].init_stack_addr,
      0xdead, 0xbeaf);

  return POK_ERRNO_OK;
}

static pok_ret_t thread_delayed_start(uint32_t id, uint64_t ns, bool_t apex) {
  if (POK_CURRENT_PARTITION.thread_index_low > id ||
      POK_CURRENT_PARTITION.thread_index_high < id)
    return POK_ERRNO_THREADATTR;
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
    return POK_ERRNO_MODE;
#endif

  uint64_t release = 0, deadline = (uint64_t)INFINITE_TIME_VALUE;
  const bool_t apex_normal =
      apex && POK_CURRENT_PARTITION.mode == POK_PARTITION_MODE_NORMAL;

#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_NEEDS_SMALL_APEX_WORKER)
  if (apex) {
    pok_thread_t *thread = &pok_threads[id];
    if (id >= POK_CURRENT_PARTITION.thread_index_high ||
        thread->state != POK_STATE_STOPPED ||
        current_threads[thread->processor_affinity] == id)
      return POK_ERRNO_MODE;

    if (apex_normal) {
      uint64_t base = POK_GETTICK();
      if ((thread->period != INFINITE_TIME_VALUE &&
           !pok_sched_apex_processing_start(thread->partition, base, &base)) ||
          !pok_apex_time_add(base, ns, &release) ||
          (thread->time_capacity >= 0 &&
           !pok_apex_time_add(release, thread->time_capacity, &deadline)))
        return POK_ERRNO_SIZE;
    }

    pok_space_context_init(thread->initial_context, thread->partition,
                           (uint32_t)thread->entry, thread->processor_affinity,
                           thread->init_stack_addr, 0xdead, 0xbeaf);
    thread->sp = thread->initial_context;
  } else
#endif
#if defined(__sparc__)
      if (id < POK_CURRENT_PARTITION.thread_index_high &&
          pok_threads[id].state == POK_STATE_STOPPED) {
    /* Native starts must not reset the shared idle frame. */
    pok_thread_t *thread = &pok_threads[id];
    pok_space_context_init(thread->initial_context, thread->partition,
                           (uint32_t)thread->entry, thread->processor_affinity,
                           thread->init_stack_addr, 0xdead, 0xbeaf);
    thread->sp = thread->initial_context;
  }
#else
#if !defined(__i386__) && !defined(__powerpc__)
  (void)apex;
#endif
  pok_context_reset(POK_USER_STACK_SIZE, pok_threads[id].init_stack_addr);
#endif
  pok_threads[id].priority = pok_threads[id].base_priority;
  pok_threads[id].timer_sleep = FALSE;
  pok_threads[id].apex_start_pending = apex && (!apex_normal || ns != 0);
  if (apex_normal) {
    pok_thread_t *thread = &pok_threads[id];
    thread->end_time = deadline;
    if (thread->period != INFINITE_TIME_VALUE) {
      thread->next_activation = release;
      thread->state = POK_STATE_WAIT_NEXT_ACTIVATION;
    } else {
      if (ns == 0) {
        pok_sched_unlock_thread(id);
      } else {
        thread->wakeup_time = release;
        thread->state = POK_STATE_WAITING;
      }
      pok_global_sched();
    }
    return POK_ERRNO_OK;
  }
  if ((long long)pok_threads[id].period == INFINITE_TIME_VALUE) {
    if (pok_partitions[pok_threads[id].partition].mode ==
        POK_PARTITION_MODE_NORMAL) {
      if (ns == 0) {
        pok_sched_unlock_thread(id);
        if (pok_threads[id].time_capacity > 0)
          pok_threads[id].end_time =
              POK_GETTICK() + pok_threads[id].time_capacity;
      } else {
        pok_threads[id].state = POK_STATE_WAITING;
        pok_threads[id].wakeup_time = POK_GETTICK() + ns;
      }
      // the preemption is always enabled so
      pok_global_sched();
    } else // the partition mode is cold or warm start
    {
      pok_threads[id].state = POK_STATE_DELAYED_START;
      pok_threads[id].wakeup_time = ns;
    }
  } else {
    if (pok_partitions[pok_threads[id].partition].mode ==
        POK_PARTITION_MODE_NORMAL) { // set the first release point
      pok_threads[id].next_activation = ns + POK_GETTICK();
      pok_threads[id].end_time =
          pok_threads[id].deadline + pok_threads[id].next_activation;
    } else {
      pok_threads[id].state = POK_STATE_DELAYED_START;
      pok_threads[id].wakeup_time =
          ns; // temporarly storing the delay, see set_partition_mode
    }
  }
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_delayed_start(const uint32_t id, const uint32_t us) {
  return thread_delayed_start(id, (uint64_t)us * 1000, FALSE);
}

#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_NEEDS_SMALL_APEX_WORKER)
pok_ret_t pok_thread_delayed_start_apex(uint32_t id, uint64_t ns) {
  if (id < POK_CURRENT_PARTITION.thread_index_low ||
      id >= POK_CURRENT_PARTITION.thread_index_high)
    return POK_ERRNO_PARAM;
  if (ns > 0x7fffffffffffffffULL)
    return POK_ERRNO_PARAM;
  return thread_delayed_start(id, ns, TRUE);
}
#endif

pok_ret_t pok_thread_get_status(const uint32_t id, pok_thread_attr_t *attr) {
  if (POK_CURRENT_PARTITION.thread_index_low > id ||
      POK_CURRENT_PARTITION.thread_index_high < id)
    return POK_ERRNO_PARAM;
  attr->deadline = pok_threads[id].end_time;
  attr->state = pok_threads[id].state;
  attr->priority = pok_threads[id].priority;
  attr->entry = pok_threads[id].entry;
  attr->period = pok_threads[id].period;
  attr->time_capacity = pok_threads[id].time_capacity;
  attr->stack_size = POK_USER_STACK_SIZE;
  attr->processor_affinity = get_proc_partition_id(
      POK_SCHED_CURRENT_PARTITION, pok_threads[id].processor_affinity);
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_set_priority(const uint32_t id, const uint32_t priority) {
  if (POK_CURRENT_PARTITION.thread_index_low > id ||
      POK_CURRENT_PARTITION.thread_index_high < id)
    return POK_ERRNO_PARAM;
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
    return POK_ERRNO_MODE;
#endif
#ifdef POK_HAS_FIFO_SCHEDULER
  bool_t changed = pok_threads[id].priority != (uint8_t)priority;
#endif
  pok_threads[id].priority = priority;
#ifdef POK_HAS_FIFO_SCHEDULER
  if (changed)
    pok_sched_requeue_ready(id);
#endif
  /* preemption is always enabled so ... */
  pok_global_sched();
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_update_priority_apex(uint32_t id, uint32_t priority,
                                          bool_t *reschedule) {
  *reschedule = FALSE;
  if (id < POK_CURRENT_PARTITION.thread_index_low ||
      id >= POK_CURRENT_PARTITION.thread_index_high || priority < 1 ||
      priority > 63)
    return POK_ERRNO_PARAM;
  if (pok_threads[id].state == POK_STATE_STOPPED)
    return POK_ERRNO_MODE;

#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  pok_lockobj_t *outer = pok_threads[id].ceiling_top;
  if (outer) {
    while (outer->previous_ceiling)
      outer = outer->previous_ceiling;
    /* Leave effective ceilings unchanged until the last unlock. */
    outer->saved_priority = priority;
    return POK_ERRNO_OK;
  }
#endif
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
    return POK_ERRNO_MODE;
#endif
  pok_threads[id].priority = priority;
  if (pok_threads[id].state == POK_STATE_RUNNABLE) {
#ifdef POK_HAS_FIFO_SCHEDULER
    pok_sched_requeue_ready(id);
#endif
    *reschedule = TRUE;
  }
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_set_priority_apex(uint32_t id, uint32_t priority) {
  bool_t reschedule;
  const pok_ret_t result =
      pok_thread_update_priority_apex(id, priority, &reschedule);
  if (reschedule)
    pok_global_sched();
  return result;
}

pok_ret_t pok_thread_resume(const uint32_t id) {
  if (POK_CURRENT_PARTITION.thread_index_low > id ||
      POK_CURRENT_PARTITION.thread_index_high < id)
    return POK_ERRNO_THREADATTR;
  pok_threads[id].wakeup_time = POK_GETTICK();
  pok_sched_unlock_thread(id);
  /* preemption is always enabled */
  pok_global_sched();
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_suspend_apex(uint32_t id) {
  if (id < POK_CURRENT_PARTITION.thread_index_low ||
      id >= POK_CURRENT_PARTITION.thread_index_high ||
      id == POK_SCHED_CURRENT_THREAD)
    return POK_ERRNO_PARAM;
  pok_thread_t *thread = &pok_threads[id];
#ifdef POK_NEEDS_LOCKOBJECTS
  if (thread->ceiling_top || thread->ceiling_wait)
    return POK_ERRNO_MODE;
#endif
  if (thread->period != 0 && thread->period != INFINITE_TIME_VALUE)
    return POK_ERRNO_MODE;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  if ((thread->state == POK_STATE_LOCK || thread->state == POK_STATE_WAITING) &&
      thread->apex_sem_wait) {
    thread->state = POK_STATE_SUSPENDED_SEM;
    return POK_ERRNO_OK;
  }
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  if ((thread->state == POK_STATE_LOCK || thread->state == POK_STATE_WAITING) &&
      thread->apex_event_wait) {
    thread->state = POK_STATE_SUSPENDED_EVENT;
    return POK_ERRNO_OK;
  }
  if (thread->state == POK_STATE_SUSPENDED_EVENT)
    return POK_ERRNO_READY;
#endif
  if (thread->state == POK_STATE_SUSPENDED ||
      thread->state == POK_STATE_SUSPENDED_SLEEP ||
      thread->state == POK_STATE_SUSPENDED_SEM)
    return POK_ERRNO_READY;
  if (thread->state == POK_STATE_WAITING && pok_thread_has_apex_timer(thread)) {
    thread->state = POK_STATE_SUSPENDED_SLEEP;
    return POK_ERRNO_OK;
  }
  if (thread->state != POK_STATE_RUNNABLE)
    return POK_ERRNO_MODE;

  thread->state = POK_STATE_SUSPENDED;
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_resume_apex(uint32_t id) {
  if (id < POK_CURRENT_PARTITION.thread_index_low ||
      id >= POK_CURRENT_PARTITION.thread_index_high ||
      id == POK_SCHED_CURRENT_THREAD)
    return POK_ERRNO_PARAM;
  if (pok_threads[id].state == POK_STATE_FAULTED)
    return pok_thread_resume(id);
  if (pok_threads[id].state == POK_STATE_STOPPED ||
      (pok_threads[id].period != 0 &&
       pok_threads[id].period != INFINITE_TIME_VALUE))
    return POK_ERRNO_MODE;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  if (pok_threads[id].state == POK_STATE_SUSPENDED_SEM) {
    pok_threads[id].state =
        pok_threads[id].apex_sem_deadline ? POK_STATE_WAITING : POK_STATE_LOCK;
    return POK_ERRNO_OK;
  }
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  if (pok_threads[id].state == POK_STATE_SUSPENDED_EVENT) {
    pok_threads[id].state = pok_threads[id].apex_event_deadline
                                ? POK_STATE_WAITING
                                : POK_STATE_LOCK;
    return POK_ERRNO_OK;
  }
#endif
  if (pok_threads[id].state == POK_STATE_SUSPENDED_SLEEP) {
    if (pok_threads[id].wakeup_time <= POK_GETTICK()) {
      pok_threads[id].apex_start_pending = FALSE;
      return pok_thread_resume(id);
    }
    pok_threads[id].state = POK_STATE_WAITING;
    return POK_ERRNO_OK;
  }
  if (pok_threads[id].state != POK_STATE_SUSPENDED)
    return POK_ERRNO_READY;
  return pok_thread_resume(id);
}

pok_ret_t pok_thread_stop_apex(uint32_t id) {
  if (id < POK_CURRENT_PARTITION.thread_index_low ||
      id >= POK_CURRENT_PARTITION.thread_index_high ||
      id == POK_SCHED_CURRENT_THREAD ||
      id == POK_CURRENT_PARTITION.thread_main ||
      id == POK_CURRENT_PARTITION.thread_error)
    return POK_ERRNO_PARAM;
  if (pok_threads[id].state == POK_STATE_STOPPED)
    return POK_ERRNO_READY;
  if (pok_threads[id].state == POK_STATE_FAULTED) {
    pok_sched_stop_thread(id);
    return POK_ERRNO_OK;
  }
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  if (pok_threads[id].apex_sem_wait &&
      ((pok_threads[id].apex_sem_buffer_wait &&
        pok_threads[id].apex_sem_granted) ||
       pok_threads[id].state == POK_STATE_LOCK ||
       pok_threads[id].state == POK_STATE_WAITING ||
       pok_threads[id].state == POK_STATE_SUSPENDED_SEM)) {
    if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
      return POK_ERRNO_MODE;
    return pok_lockobj_cancel_apex_sem_wait(id);
  }
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
#ifdef POK_ARCH_SPARC
  if (pok_threads[id].apex_event_pending) {
#else
  if (pok_threads[id].apex_event_wait &&
      (pok_threads[id].state == POK_STATE_LOCK ||
       pok_threads[id].state == POK_STATE_WAITING ||
       pok_threads[id].state == POK_STATE_SUSPENDED_EVENT)) {
#endif
#ifdef POK_NEEDS_LOCKOBJECTS
    if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
      return POK_ERRNO_MODE;
#endif
    return pok_lockobj_cancel_apex_event_wait(id);
  }
#endif
#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
  if (pok_threads[id].apex_framed_grant) {
    pok_sched_stop_thread(id);
    return POK_ERRNO_OK;
  }
#endif
  if (pok_threads[id].state != POK_STATE_RUNNABLE &&
      pok_threads[id].state != POK_STATE_SUSPENDED &&
      !pok_thread_waiting_for_release(&pok_threads[id]) &&
      !((pok_threads[id].state == POK_STATE_WAITING ||
         pok_threads[id].state == POK_STATE_SUSPENDED_SLEEP) &&
        pok_thread_has_apex_timer(&pok_threads[id])))
    return POK_ERRNO_MODE;
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[id].ceiling_top || pok_threads[id].ceiling_wait)
    return POK_ERRNO_MODE;
#endif
  pok_threads[id].timer_sleep = FALSE;
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  pok_lockobj_stop_buffer_transfer(id);
#else
  pok_sched_stop_thread(id);
#endif
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_suspend_target(const uint32_t id) {
  if (POK_CURRENT_PARTITION.thread_index_low > id ||
      POK_CURRENT_PARTITION.thread_index_high < id ||
      id == POK_SCHED_CURRENT_THREAD)
    return POK_ERRNO_THREADATTR;
  pok_threads[id].state = POK_STATE_STOPPED;
  return POK_ERRNO_OK;
}
