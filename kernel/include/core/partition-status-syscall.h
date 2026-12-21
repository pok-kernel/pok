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

#ifndef POK_CORE_PARTITION_STATUS_SYSCALL_H
#define POK_CORE_PARTITION_STATUS_SYSCALL_H

#include <core/partition.h>
#include <core/syscall.h>

/* Restricted targets supply the current partition's writable guest region. */
static inline pok_ret_t
pok_partition_status_syscall(uint32_t number, uint32_t arity, uint32_t addr,
                             uint32_t rw_base, uint32_t rw_size) {
  if (arity != 2 || addr < rw_base)
    return POK_ERRNO_EINVAL;
  const uint32_t offset = addr - rw_base;
#define READ_PARTITION_FIELD(type, getter)                                     \
  do {                                                                         \
    if (sizeof(type) > rw_size || offset > rw_size - sizeof(type) ||           \
        addr % _Alignof(type) != 0)                                            \
      return POK_ERRNO_EINVAL;                                                 \
    return getter((type *)addr);                                               \
  } while (0)
  switch (number) {
  case POK_SYSCALL_PARTITION_GET_ID:
    READ_PARTITION_FIELD(uint8_t, pok_current_partition_get_id);
  case POK_SYSCALL_PARTITION_GET_PERIOD:
    READ_PARTITION_FIELD(uint64_t, pok_current_partition_get_period);
  case POK_SYSCALL_PARTITION_GET_DURATION:
    READ_PARTITION_FIELD(uint64_t, pok_current_partition_get_duration);
  case POK_SYSCALL_PARTITION_GET_LOCK_LEVEL:
    READ_PARTITION_FIELD(uint32_t, pok_current_partition_get_lock_level);
  case POK_SYSCALL_PARTITION_GET_OPERATING_MODE:
    READ_PARTITION_FIELD(pok_partition_mode_t,
                         pok_current_partition_get_operating_mode);
  case POK_SYSCALL_PARTITION_GET_ASSIGNED_CORES:
    READ_PARTITION_FIELD(uint32_t, pok_current_partition_get_assigned_cores);
  case POK_SYSCALL_PARTITION_GET_START_CONDITION:
    READ_PARTITION_FIELD(pok_start_condition_t,
                         pok_current_partition_get_start_condition);
  default:
    return POK_ERRNO_EPERM;
  }
#undef READ_PARTITION_FIELD
}

#endif
