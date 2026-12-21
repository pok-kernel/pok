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

#ifndef POK_CORE_SMALL_PARTITION_HANDLER_H
#define POK_CORE_SMALL_PARTITION_HANDLER_H

#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
#include <core/error.h>
#include <core/small-partition-worker.h>

static inline pok_ret_t pok_small_handler_create(uint8_t pid, uint32_t arity,
                                                 uint32_t size, uint32_t entry,
                                                 uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2)
    return POK_ERRNO_EINVAL;
  if (part->thread_error)
    return POK_ERRNO_EXISTS;
  if (POK_SCHED_CURRENT_THREAD != part->thread_main)
    return POK_ERRNO_MODE;
  uint32_t pc = entry;
#ifdef POK_ARCH_ARM
  if (!(pc & 1u))
    return POK_ERRNO_EINVAL;
  pc &= ~1u;
#else
  if (pc & 1u)
    return POK_ERRNO_EINVAL;
#endif
  if (!size || size > pok_small_partition_stack_size(part) ||
      !pok_small_worker_output(part->base_addr, region_size, pc, 2))
    return POK_ERRNO_EINVAL;

  return pok_error_thread_create(size, (void *)entry);
}
static inline pok_ret_t pok_small_handler_raise(uint8_t pid, uint32_t arity,
                                                uint32_t msg, uint32_t len,
                                                uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || len > POK_ERROR_MAX_MSG_SIZE ||
      !pok_small_worker_output(part->base_addr, 2 * region_size, msg, len))
    return POK_ERRNO_EINVAL;
  pok_error_raise_application_error((char *)msg, len);
  return POK_ERRNO_OK;
}

static inline pok_ret_t pok_small_handler_get(uint8_t pid, uint32_t arity,
                                              uint32_t out, uint32_t arg,
                                              uint32_t region_size) {
  const pok_partition_t *part = &pok_partitions[pid];
  if (!(POK_CONFIG_SMALL_APEX_HANDLER_MASK & (1u << pid)))
    return POK_ERRNO_EPERM;
  if (arity != 2 || arg > 2 || out % _Alignof(pok_error_status_t) ||
      !pok_small_worker_output(part->base_addr + region_size, region_size, out,
                               sizeof(pok_error_status_t)))
    return POK_ERRNO_EINVAL;
  return pok_error_get((pok_error_status_t *)out, arg);
}
#endif
#endif
