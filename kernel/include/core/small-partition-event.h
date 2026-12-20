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
#include <core/lockobj.h>
#include <core/small-partition-worker.h>
#include <errno.h>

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
  if (result == POK_ERRNO_OK)
    *(pok_lockobj_id_t *)out = id;
  return result;
}
#endif
#endif
