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

#ifndef POK_CORE_SMALL_PARTITION_WORKER_H
#define POK_CORE_SMALL_PARTITION_WORKER_H

#include <core/partition.h>
#include <core/sched.h>
#include <core/small-partition-stack.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <core/time.h>
#include <libc.h>

static inline bool_t pok_small_worker_output(uint32_t base, uint32_t size,
                                             uint32_t addr, uint32_t len) {
  return addr >= base && len <= size && addr - base <= size - len;
}

static inline pok_ret_t pok_small_worker_id(uint8_t pid, uint32_t arity,
                                            uint32_t out, uint32_t arg,
                                            uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (arity != 2 || arg != 0 || out % _Alignof(uint32_t) ||
      !pok_small_worker_output(part->base_addr + region_size, region_size, out,
                               sizeof(uint32_t)))
    return POK_ERRNO_EINVAL;
  return pok_sched_get_current((uint32_t *)out);
}

static inline bool_t pok_small_worker_can_stop_self(uint8_t pid) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t tid = POK_SCHED_CURRENT_THREAD;
  return part->mode == POK_PARTITION_MODE_NORMAL &&
         tid >= part->thread_index_low &&
         tid - part->thread_index_low < part->thread_index &&
         tid != part->thread_main && tid != part->thread_error;
}

#if defined(POK_NEEDS_SMALL_APEX_WORKER) ||                                    \
    defined(POK_CONFIG_SMALL_APEX_HANDLER_MASK)
static inline bool_t pok_small_can_stop_self(uint8_t pid) {
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
  if ((POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)) &&
      pok_partitions[pid].thread_error == POK_SCHED_CURRENT_THREAD &&
      pok_partitions[pid].thread_error != 0)
    return TRUE;
#endif
#ifdef POK_NEEDS_SMALL_APEX_WORKER
  return (POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)) &&
         pok_small_worker_can_stop_self(pid);
#else
  return FALSE;
#endif
}
#endif

static inline pok_ret_t pok_small_worker_set_priority(uint8_t pid, uint32_t tid,
                                                      uint32_t priority,
                                                      bool_t *reschedule) {
  if (reschedule)
    *reschedule = FALSE;
  const pok_partition_t *part = &pok_partitions[pid];
  /* Public APEX priorities are in the range 1 through 63. */
  if (priority < 1 || priority > 63 || tid < part->thread_index_low ||
      tid - part->thread_index_low >= part->thread_index ||
      tid == part->thread_main || tid == part->thread_error)
    return POK_ERRNO_EINVAL;
  if (part->mode != POK_PARTITION_MODE_NORMAL ||
      pok_threads[tid].state == POK_STATE_STOPPED)
    return POK_ERRNO_MODE;
  return reschedule ? pok_thread_update_priority_apex(tid, priority, reschedule)
                    : pok_thread_set_priority(tid, priority);
}

#ifdef POK_NEEDS_SMALL_APEX_WORKER
static inline pok_ret_t pok_small_worker_ready_peer(uint8_t pid, uint32_t call,
                                                    uint32_t arity, uint32_t id,
                                                    uint32_t arg) {
  const pok_partition_t *part = &pok_partitions[pid];
  const bool_t init_stop = call == POK_SYSCALL_THREAD_STOP &&
                           POK_SCHED_CURRENT_THREAD == part->thread_main &&
                           (part->mode == POK_PARTITION_MODE_INIT_COLD ||
                            part->mode == POK_PARTITION_MODE_INIT_WARM);
  const bool_t error_handler = part->mode == POK_PARTITION_MODE_NORMAL &&
                               part->thread_error != 0 &&
                               POK_SCHED_CURRENT_THREAD == part->thread_error;
  if (!(POK_CONFIG_SMALL_APEX_WORKER_MASK & (1u << pid)) ||
      (!init_stop && !error_handler && !pok_small_worker_can_stop_self(pid)))
    return POK_ERRNO_MODE;
  if (arity != 2 || arg != 1 || id < part->thread_index_low ||
      id - part->thread_index_low >= part->thread_index ||
      id == POK_SCHED_CURRENT_THREAD || id == part->thread_main ||
      id == part->thread_error)
    return POK_ERRNO_PARAM;

  pok_thread_t *thread = &pok_threads[id];
  if (thread->state == POK_STATE_FAULTED) {
    if (call == POK_SYSCALL_THREAD_STOP)
      return pok_thread_stop_apex(id);
    if (call == POK_SYSCALL_THREAD_RESUME) {
      thread->wakeup_time = POK_GETTICK();
      pok_sched_unlock_thread(id);
      return POK_ERRNO_OK;
    }
    return POK_ERRNO_MODE;
  }
  if (call == POK_SYSCALL_THREAD_RESUME &&
      (thread->state == POK_STATE_STOPPED ||
       (thread->period != 0 && thread->period != INFINITE_TIME_VALUE)))
    return POK_ERRNO_MODE;
#ifdef POK_CONFIG_SMALL_THREAD_SLEEP_MASK
  if (pok_thread_has_apex_timer(thread) &&
      (thread->state == POK_STATE_WAITING ||
       thread->state == POK_STATE_SUSPENDED_SLEEP)) {
    if (call == POK_SYSCALL_THREAD_STOP)
      return pok_thread_stop_apex(id);
    if (call == POK_SYSCALL_THREAD_SUSPEND_TARGET)
      return pok_thread_suspend_apex(id);
    if (call != POK_SYSCALL_THREAD_RESUME)
      return POK_ERRNO_MODE;
    if (thread->state != POK_STATE_SUSPENDED_SLEEP)
      return POK_ERRNO_READY;
    if (thread->wakeup_time > POK_GETTICK())
      thread->state = POK_STATE_WAITING;
    else {
      thread->apex_start_pending = FALSE;
      pok_sched_unlock_thread(id);
    }
    return POK_ERRNO_OK;
  }
#endif
  switch (call) {
  case POK_SYSCALL_THREAD_STOP:
    if (thread->state != POK_STATE_RUNNABLE &&
        thread->state != POK_STATE_STOPPED &&
        thread->state != POK_STATE_SUSPENDED &&
        !pok_thread_waiting_for_release(thread))
      return POK_ERRNO_MODE;
    return pok_thread_stop_apex(id);
  case POK_SYSCALL_THREAD_SUSPEND_TARGET:
    if (thread->state != POK_STATE_RUNNABLE &&
        thread->state != POK_STATE_SUSPENDED)
      return POK_ERRNO_MODE;
    return pok_thread_suspend_apex(id);
  case POK_SYSCALL_THREAD_RESUME:
    if (thread->state != POK_STATE_SUSPENDED)
      return POK_ERRNO_READY;
    pok_sched_unlock_thread(id);
    return POK_ERRNO_OK;
  default:
    return POK_ERRNO_PARAM;
  }
}
#endif

static inline pok_ret_t pok_small_worker_create(uint8_t pid, uint32_t out,
                                                uint32_t in,
                                                uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t base = part->base_addr;
  if (POK_SCHED_CURRENT_THREAD != part->thread_main)
    return POK_ERRNO_MODE;
  if (out % _Alignof(uint32_t) || in % _Alignof(pok_thread_attr_t) ||
      !pok_small_worker_output(base + region_size, region_size, out,
                               sizeof(uint32_t)) ||
      !pok_small_worker_output(base + region_size, region_size, in,
                               sizeof(pok_thread_attr_t)))
    return POK_ERRNO_EINVAL;

  pok_thread_attr_t attr;
  memcpy(&attr, (const void *)in, sizeof(attr));
  uint32_t entry = (uint32_t)attr.entry;
#ifdef POK_ARCH_ARM
  if (!(entry & 1u))
    return POK_ERRNO_EINVAL;
  entry &= ~1u;
#else
  if (entry & 1u)
    return POK_ERRNO_EINVAL;
#endif
  if (!pok_small_worker_output(base, region_size, entry, 2) ||
      attr.processor_affinity != 0 ||
      attr.stack_size > pok_small_partition_stack_size(part))
    return POK_ERRNO_EINVAL;

  if (!pok_partition_apex_period_valid(pid, attr.period))
    return POK_ERRNO_SIZE;
  uint32_t worker;
  const pok_ret_t result = pok_partition_thread_create(&worker, &attr, pid);
  if (result == POK_ERRNO_OK) {
    pok_sched_stop_thread(worker);
    *(uint32_t *)out = worker;
  }
  return result;
}

/* Only the init thread can prepare a configured worker for first start. */
static inline pok_ret_t pok_small_worker_control(uint8_t pid, uint32_t call,
                                                 uint32_t id, uint32_t arg,
                                                 uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const bool_t init = POK_SCHED_CURRENT_THREAD == part->thread_main &&
                      (part->mode == POK_PARTITION_MODE_INIT_COLD ||
                       part->mode == POK_PARTITION_MODE_INIT_WARM);
  const bool_t normal_start =
      part->mode == POK_PARTITION_MODE_NORMAL &&
      (call == POK_SYSCALL_APEX_DELAYED_START ||
       (call == POK_SYSCALL_THREAD_DELAYED_START &&
        POK_SCHED_CURRENT_THREAD != part->thread_error));
  if (call != POK_SYSCALL_THREAD_STATUS && !init && !normal_start)
    return POK_ERRNO_MODE;
  if (id < part->thread_index_low ||
      id - part->thread_index_low >= part->thread_index ||
      id == part->thread_main)
    return POK_ERRNO_EINVAL;

  switch (call) {
  case POK_SYSCALL_THREAD_STATUS: {
    if (arg % _Alignof(pok_thread_attr_t) ||
        !pok_small_worker_output(part->base_addr + region_size, region_size,
                                 arg, sizeof(pok_thread_attr_t)))
      return POK_ERRNO_EINVAL;
    pok_thread_attr_t status;
    memset(&status, 0, sizeof(status));
    const pok_ret_t result = pok_thread_get_status(id, &status);
    if (result == POK_ERRNO_OK)
      memcpy((void *)arg, &status, sizeof(status));
    return result;
  }
  case POK_SYSCALL_THREAD_SUSPEND_TARGET:
    /* CREATE_PROCESS checks that the worker was left dormant. */
    return arg == 0 && pok_threads[id].state == POK_STATE_STOPPED
               ? POK_ERRNO_OK
               : POK_ERRNO_MODE;
  case POK_SYSCALL_THREAD_DELAYED_START:
  case POK_SYSCALL_APEX_DELAYED_START: {
    if (pok_threads[id].state != POK_STATE_STOPPED || id == part->thread_error)
      return POK_ERRNO_MODE;
    uint64_t delay = (uint64_t)arg * 1000;
    if (call == POK_SYSCALL_APEX_DELAYED_START) {
      if (!pok_small_worker_output(part->base_addr + region_size, region_size,
                                   arg, sizeof(delay)))
        return POK_ERRNO_EINVAL;
      memcpy(&delay, (const void *)arg, sizeof(delay));
    }
    if (delay != 0) {
#ifdef POK_CONFIG_SMALL_THREAD_SLEEP_MASK
      if (!(POK_CONFIG_SMALL_THREAD_SLEEP_MASK & (1u << pid)))
        return POK_ERRNO_MODE;
#else
      return POK_ERRNO_MODE;
#endif
    }
#ifdef POK_NEEDS_SMALL_APEX_WORKER
    return pok_thread_delayed_start_apex(id, delay);
#else
    return POK_ERRNO_MODE;
#endif
  }
  default:
    return POK_ERRNO_EPERM;
  }
}

#endif
