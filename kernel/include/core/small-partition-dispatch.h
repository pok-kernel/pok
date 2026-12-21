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

#ifndef POK_SMALL_PARTITION_DISPATCH_H
#define POK_SMALL_PARTITION_DISPATCH_H

/* Included after the checked FIFO, worker, event and semaphore helpers.
 * Architecture dispatchers still own trap-frame updates and rescheduling. */
#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK) ||                                \
    defined(POK_CONFIG_ARM_FIFO_BLOCKING) ||                                   \
    defined(POK_NEEDS_SMALL_APEX_WORKER)
static pok_ret_t small_dispatch_stop(uint32_t pid, uint32_t arity,
                                     uint32_t addr, uint32_t length) {
  pok_ret_t result = POK_ERRNO_EPERM;
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
  if (fifo_pending_peer(pid, arity, addr, length)) {
    fifo_cancel(addr);
    pok_sched_stop_thread(addr);
    return POK_ERRNO_OK;
  }
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  if (pok_small_semaphore_pending_peer(pid, arity, addr, length)) {
    return pok_thread_stop_apex(addr);
  }
#endif
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  result = pok_small_event_stop_peer(pid, arity, addr, length);
#endif
#ifdef POK_NEEDS_SMALL_APEX_WORKER
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  if ((result == POK_ERRNO_MODE || result == POK_ERRNO_EPERM) &&
      !(addr < POK_CONFIG_NB_THREADS && small_event_waiting[addr]))
#endif
    result = pok_small_worker_ready_peer(pid, POK_SYSCALL_THREAD_STOP, arity,
                                         addr, length);
#endif
  return result;
}
#endif

#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
static pok_ret_t small_dispatch_lockobj_create(uint32_t pid, uint32_t arity,
                                               uint32_t addr, uint32_t length) {
  pok_ret_t result;
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  result = pok_small_event_create(pid, arity, addr, length, REGION_SIZE);
  if (result != POK_ERRNO_EINVAL && result != POK_ERRNO_EPERM)
    return result;
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  result = pok_small_semaphore_create(pid, arity, addr, length, REGION_SIZE);
#endif
  return result;
}
#endif
#ifdef POK_NEEDS_SMALL_APEX_WORKER
typedef enum {
  SMALL_PEER_DONE,
  SMALL_PEER_RESUME_SEMAPHORE,
  SMALL_PEER_DISPATCH_EVENT,
  SMALL_PEER_STARTUP_CHECK,
} small_peer_route_t;

static small_peer_route_t
small_dispatch_suspend_resume(uint32_t pid, uint32_t arity, uint32_t addr,
                              uint32_t length, bool_t resume,
                              pok_ret_t *result) {
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
  if (fifo_pending_peer(pid, arity, addr, length)) {
    *result = fifo_suspend_resume(addr, resume);
    return SMALL_PEER_DONE;
  }
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  if (pok_small_semaphore_pending_peer(pid, arity, addr, length)) {
    /* Arm must save its current stack pointer before resuming the waiter. */
    if (resume)
      return SMALL_PEER_RESUME_SEMAPHORE;
    *result = pok_thread_suspend_apex(addr);
    return SMALL_PEER_DONE;
  }
#endif
  if (!resume && length != 1)
    return SMALL_PEER_STARTUP_CHECK;
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  *result = pok_small_event_suspend_resume(pid, arity, addr, length, resume);
  if (resume && *result == POK_ERRNO_OK)
    return SMALL_PEER_DISPATCH_EVENT;
  if ((*result == POK_ERRNO_MODE || *result == POK_ERRNO_EPERM) &&
      !(addr < POK_CONFIG_NB_THREADS && small_event_waiting[addr]))
#endif
    *result = pok_small_worker_ready_peer(
        pid,
        resume ? POK_SYSCALL_THREAD_RESUME : POK_SYSCALL_THREAD_SUSPEND_TARGET,
        arity, addr, length);
  return SMALL_PEER_DONE;
}
#endif

#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
static bool_t small_queue_restart(uint32_t pid, bool_t warm, bool_t requested) {
  if (pid >= POK_CONFIG_NB_PARTITIONS ||
      !(POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)) ||
      pid != POK_SCHED_CURRENT_PARTITION || restart_after[pid] ||
      POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_NORMAL)
    return FALSE;
  restart_warm[pid] = warm;
  restart_requested[pid] = requested;
  restart_after[pid] = pok_sched_next_deadline;
  POK_CURRENT_PARTITION.mode = POK_PARTITION_MODE_RESTART;
  return TRUE;
}

bool_t pok_small_hm_request_restart(uint8_t pid, bool_t warm) {
  return small_queue_restart(pid, warm, FALSE);
}

#ifdef POK_NEEDS_SMALL_APEX_WORKER
static bool_t small_dispatch_request_restart(uint32_t pid, bool_t warm) {
  if (POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error ||
      !small_queue_restart(pid, warm, TRUE))
    return FALSE;
  POK_CURRENT_THREAD.state = POK_STATE_STOPPED;
  POK_SCHED_CURRENT_THREAD = IDLE_THREAD;
  return TRUE;
}
#endif
#endif
#endif
