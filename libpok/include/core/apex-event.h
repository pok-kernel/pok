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

#ifndef POK_LIBPOK_APEX_EVENT_H
#define POK_LIBPOK_APEX_EVENT_H

#include <core/lockobj.h>
#include <core/syscall.h>

static inline pok_ret_t pok_event_apex_operation(pok_event_id_t id,
                                                 pok_lockobj_operation_t op,
                                                 uint64_t *value) {
  pok_lockobj_lockattr_t attr = {
      .operation = op,
      .obj_kind = POK_LOCKOBJ_KIND_EVENT,
      .timeout = value ? *value : 0,
  };
  const pok_ret_t result =
      pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, id, (uint32_t)&attr);
  if (value && result == POK_ERRNO_OK)
    *value = attr.timeout;
  return result;
}

#endif
