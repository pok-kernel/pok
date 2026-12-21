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

#ifdef POK_NEEDS_MIDDLEWARE
#ifdef POK_NEEDS_BLACKBOARDS

#include <core/lockobj.h>
#include <core/syscall.h>
#include <errno.h>
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
#include <pok-small-event-abi.h>
#endif
#include <libc/string.h>
#include <middleware/blackboard.h>
#include <types.h>

extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];

pok_ret_t pok_blackboard_status(const pok_blackboard_id_t id,
                                pok_blackboard_status_t *status) {
  if (id >= POK_CONFIG_NB_BLACKBOARDS) {
    return POK_ERRNO_EINVAL;
  }

#ifdef POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL
  if (!pok_blackboards[id].ready)
    return POK_ERRNO_EINVAL;
#endif
  status->waiting_processes = pok_blackboards[id].waiting_processes;
  status->msg_size = pok_blackboards[id].size;
  status->empty = pok_blackboards[id].empty;

  return POK_ERRNO_OK;
}

pok_ret_t pok_blackboard_status_apex(pok_blackboard_id_t id,
                                     pok_blackboard_status_t *status,
                                     uint32_t *waiting) {
  if (id >= POK_CONFIG_NB_BLACKBOARDS || !pok_blackboards[id].ready)
    return POK_ERRNO_EINVAL;
  const pok_ret_t rc = pok_blackboard_status(id, status);
  if (rc != POK_ERRNO_OK)
    return rc;

#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  const pok_blackboard_t *board = &pok_blackboards[id];
  pok_small_blackboard_waiters_t query = {.copy_lock = board->copy_lock};
  const pok_ret_t result =
      pok_syscall2((pok_syscall_id_t)POK_SMALL_BLACKBOARD_WAITER_COUNT_SVC,
                   board->lock, (uint32_t)&query);
  if (result == POK_ERRNO_OK)
    *waiting = query.count;
  return result;
#elif defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL)
  *waiting = 0;
  return POK_ERRNO_OK;
#else
  pok_lockobj_lockattr_t attr = {
      .operation = LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT,
      .obj_kind = POK_LOCKOBJ_KIND_EVENT,
  };
  const pok_ret_t result = pok_syscall2(
      POK_SYSCALL_LOCKOBJ_OPERATION, pok_blackboards[id].lock, (uint32_t)&attr);
  if (result == POK_ERRNO_OK)
    *waiting = attr.timeout;
  return result;
#endif
}

#endif /* POK_NEEDS_BLACKBOARDS */
#endif
