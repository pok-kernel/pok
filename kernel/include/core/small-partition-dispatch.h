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
      !(addr < POK_CONFIG_NB_THREADS && pok_threads[addr].apex_event_pending))
#endif
    result = pok_small_worker_ready_peer(pid, POK_SYSCALL_THREAD_STOP, arity,
                                         addr, length);
#endif
  return result;
}
#endif

#if defined(POK_CONFIG_SMALL_EVENT_MASK) ||                                    \
    defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
static pok_ret_t small_dispatch_lockobj_operation(uint32_t pid, uint32_t arity,
                                                  uint32_t id, uint32_t in) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t base = part->base_addr + REGION_SIZE;
  if (arity != 2 || in % _Alignof(pok_lockobj_lockattr_t) ||
      !pok_small_worker_output(base, REGION_SIZE, in,
                               sizeof(pok_lockobj_lockattr_t)))
    return POK_ERRNO_EINVAL;

  pok_lockobj_lockattr_t attr;
  memcpy(&attr, (const void *)in, sizeof(attr));
  bool_t copy_result = FALSE;
  switch (attr.obj_kind) {
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  case POK_LOCKOBJ_KIND_EVENT:
    if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
      return POK_ERRNO_EPERM;
    switch (attr.operation) {
    case LOCKOBJ_OPERATION_EVENT_APEX_STATUS:
    case LOCKOBJ_OPERATION_BLACKBOARD_APEX_WAITERS:
      copy_result = TRUE;
      break;
    case LOCKOBJ_OPERATION_EVENT_APEX_POLL:
    case LOCKOBJ_OPERATION_EVENT_APEX_SET:
    case LOCKOBJ_OPERATION_EVENT_APEX_RESET:
    case LOCKOBJ_OPERATION_EVENT_APEX_WAIT:
    case LOCKOBJ_OPERATION_EVENT_APEX_WAIT_UNTIL:
      break;
    default:
      return POK_ERRNO_EINVAL;
    }
    break;
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  case POK_LOCKOBJ_KIND_SEMAPHORE:
    if (!(POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)))
      return POK_ERRNO_EPERM;
    if (id >= POK_CONFIG_NB_LOCKOBJECTS || id < part->lockobj_index_low ||
        id >= part->lockobj_index_high ||
        !pok_partitions_lockobjs[id].initialized)
      return POK_ERRNO_EINVAL;
    switch (attr.operation) {
    case LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT:
    case LOCKOBJ_OPERATION_SEM_STATUS:
      copy_result = TRUE;
      /* Output-only field, as with the nonblocking semaphore operations. */
      attr.timeout = 0;
      break;
    case LOCKOBJ_OPERATION_SEM_TRYWAIT:
    case LOCKOBJ_OPERATION_SEM_SIGNAL:
    case LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER:
      attr.timeout = 0;
      break;
    case LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY:
      if (attr.timeout > 0xffffffffu ||
          attr.timeout % _Alignof(pok_buffer_ring_state_t) ||
          !pok_small_worker_output(base, REGION_SIZE, (uint32_t)attr.timeout,
                                   sizeof(pok_buffer_ring_state_t)))
        return POK_ERRNO_EINVAL;
      break;
    case LOCKOBJ_OPERATION_SEM_WAIT_APEX:
    case LOCKOBJ_OPERATION_SEM_WAIT_BUFFER:
    case LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER:
    case LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION:
      break;
    default:
      return POK_ERRNO_EINVAL;
    }
    break;
#endif
  default:
    return POK_ERRNO_EINVAL;
  }

  if (id < part->lockobj_index_low || id >= part->lockobj_index_high)
    return POK_ERRNO_EINVAL;
  const pok_ret_t result = pok_lockobj_partition_wrapper(id, &attr);
  if (result == POK_ERRNO_OK && copy_result)
    ((pok_lockobj_lockattr_t *)in)->timeout = attr.timeout;
  return result;
}

static pok_ret_t small_dispatch_lockobj_create(uint32_t pid, uint32_t arity,
                                               uint32_t out, uint32_t in) {
  const uint32_t base = pok_partitions[pid].base_addr + REGION_SIZE;
  if (arity != 2 || in % _Alignof(pok_lockobj_attr_t) ||
      !pok_small_worker_output(base, REGION_SIZE, out,
                               sizeof(pok_lockobj_id_t)) ||
      !pok_small_worker_output(base, REGION_SIZE, in,
                               sizeof(pok_lockobj_attr_t)))
    return POK_ERRNO_EINVAL;

  pok_lockobj_attr_t requested;
  memcpy(&requested, (const void *)in, sizeof(requested));
  if (requested.locking_policy != POK_LOCKOBJ_POLICY_STANDARD)
    return POK_ERRNO_EINVAL;

  pok_lockobj_attr_t attr = {
      .kind = requested.kind,
      .locking_policy = POK_LOCKOBJ_POLICY_STANDARD,
  };
  switch (requested.kind) {
#ifdef POK_CONFIG_SMALL_EVENT_MASK
  case POK_LOCKOBJ_KIND_EVENT:
    if (!(POK_CONFIG_SMALL_EVENT_MASK & (1u << pid)))
      return POK_ERRNO_EPERM;
    break;
#endif
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
  case POK_LOCKOBJ_KIND_SEMAPHORE:
    if (!(POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)))
      return POK_ERRNO_EPERM;
    if ((requested.queueing_policy != POK_QUEUEING_DISCIPLINE_FIFO &&
         requested.queueing_policy != POK_QUEUEING_DISCIPLINE_PRIORITY) ||
        requested.initial_value > requested.max_value)
      return POK_ERRNO_EINVAL;
    attr.queueing_policy = requested.queueing_policy;
    attr.initial_value = requested.initial_value;
    attr.max_value = requested.max_value;
    break;
#endif
  default:
    return POK_ERRNO_EINVAL;
  }

  pok_lockobj_id_t id;
  const pok_ret_t result = pok_lockobj_partition_create(&id, &attr);
  if (result == POK_ERRNO_OK)
    *(pok_lockobj_id_t *)out = id;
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
      !(addr < POK_CONFIG_NB_THREADS && pok_threads[addr].apex_event_pending))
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
