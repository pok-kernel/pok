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

#ifndef POK_SMALL_PARTITION_SEMAPHORE_H
#define POK_SMALL_PARTITION_SEMAPHORE_H
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
#include <core/lockobj.h>
#include <core/small-partition-worker.h>
#include <core/time.h>
#include <errno.h>
#include <libc.h>

extern pok_lockobj_t pok_partitions_lockobjs[POK_CONFIG_NB_LOCKOBJECTS + 1];

static inline pok_ret_t pok_small_semaphore_create(uint8_t pid, uint32_t arity,
                                                   uint32_t out, uint32_t in,
                                                   uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t base = part->base_addr + region_size;
  if (!(POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || in % _Alignof(pok_lockobj_attr_t) ||
      !pok_small_worker_output(base, region_size, out,
                               sizeof(pok_lockobj_id_t)) ||
      !pok_small_worker_output(base, region_size, in,
                               sizeof(pok_lockobj_attr_t)))
    return POK_ERRNO_EINVAL;
  pok_lockobj_attr_t requested;
  memcpy(&requested, (const void *)in, sizeof(requested));
  if (requested.kind != POK_LOCKOBJ_KIND_SEMAPHORE ||
      requested.locking_policy != POK_LOCKOBJ_POLICY_STANDARD ||
      (requested.queueing_policy != POK_QUEUEING_DISCIPLINE_FIFO &&
       requested.queueing_policy != POK_QUEUEING_DISCIPLINE_PRIORITY) ||
      requested.initial_value > requested.max_value)
    return POK_ERRNO_EINVAL;
  const pok_lockobj_attr_t attr = {
      .kind = POK_LOCKOBJ_KIND_SEMAPHORE,
      .locking_policy = POK_LOCKOBJ_POLICY_STANDARD,
      .queueing_policy = requested.queueing_policy,
      .initial_value = requested.initial_value,
      .max_value = requested.max_value,
  };
  pok_lockobj_id_t id;
  const pok_ret_t rc = pok_lockobj_partition_create(&id, &attr);
  if (rc == POK_ERRNO_OK)
    *(pok_lockobj_id_t *)out = id;
  return rc;
}

static inline bool_t pok_small_semaphore_pending_peer(uint8_t pid,
                                                      uint32_t arity,
                                                      uint32_t tid,
                                                      uint32_t op) {
  const pok_partition_t *part = &pok_partitions[pid];
  return (POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)) && arity == 2 &&
         op == 1 && tid >= part->thread_index_low &&
         tid - part->thread_index_low < part->thread_index &&
         tid != POK_SCHED_CURRENT_THREAD && tid != part->thread_main &&
         tid != part->thread_error && pok_threads[tid].apex_sem_pending;
}

static inline pok_ret_t pok_small_semaphore_operation(uint8_t pid,
                                                      uint32_t arity,
                                                      uint32_t id, uint32_t in,
                                                      uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  const uint32_t base = part->base_addr + region_size;
  if (!(POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || id >= POK_CONFIG_NB_LOCKOBJECTS ||
      id < part->lockobj_index_low || id >= part->lockobj_index_high ||
      !pok_partitions_lockobjs[id].initialized ||
      in % _Alignof(pok_lockobj_lockattr_t) ||
      !pok_small_worker_output(base, region_size, in,
                               sizeof(pok_lockobj_lockattr_t)))
    return POK_ERRNO_EINVAL;

  pok_lockobj_lockattr_t requested;
  memcpy(&requested, (const void *)in, sizeof(requested));
  if (requested.obj_kind != POK_LOCKOBJ_KIND_SEMAPHORE ||
      (requested.operation != LOCKOBJ_OPERATION_SEM_TRYWAIT &&
       requested.operation != LOCKOBJ_OPERATION_SEM_SIGNAL &&
       requested.operation != LOCKOBJ_OPERATION_SEM_WAIT_APEX &&
       requested.operation != LOCKOBJ_OPERATION_SEM_WAIT_BUFFER &&
       requested.operation != LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER &&
       requested.operation != LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER &&
       requested.operation != LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION &&
       requested.operation != LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY &&
       requested.operation != LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT &&
       requested.operation != LOCKOBJ_OPERATION_SEM_STATUS))
    return POK_ERRNO_EINVAL;
  if (requested.operation == LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY &&
      (requested.timeout > 0xffffffffu ||
       requested.timeout % _Alignof(pok_buffer_ring_state_t) ||
       !pok_small_worker_output(base, region_size, (uint32_t)requested.timeout,
                                sizeof(pok_buffer_ring_state_t))))
    return POK_ERRNO_EINVAL;
  pok_lockobj_lockattr_t attr = {
      .obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE,
      .operation = requested.operation,
      .timeout =
          (requested.operation == LOCKOBJ_OPERATION_SEM_WAIT_APEX ||
           requested.operation == LOCKOBJ_OPERATION_SEM_WAIT_BUFFER ||
           requested.operation == LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY ||
           requested.operation == LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER ||
           requested.operation ==
               LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION)
              ? requested.timeout
              : 0,
  };
  const pok_ret_t rc = pok_lockobj_partition_wrapper(id, &attr);
  if (rc == POK_ERRNO_OK &&
      (requested.operation == LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT ||
       requested.operation == LOCKOBJ_OPERATION_SEM_STATUS))
    ((pok_lockobj_lockattr_t *)in)->timeout = attr.timeout;
  return rc;
}
#endif
#endif
