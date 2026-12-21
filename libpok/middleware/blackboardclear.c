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

#include <core/event.h>
#include <errno.h>
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
#include <core/semaphore.h>
#include <core/syscall.h>
#include <pok-small-event-abi.h>
#endif
#include <libc/string.h>
#include <middleware/blackboard.h>
#include <types.h>

extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];

pok_ret_t pok_blackboard_clear(const pok_blackboard_id_t id) {
  if (id >= POK_CONFIG_NB_BLACKBOARDS) {
    return POK_ERRNO_EINVAL;
  }

#if defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) ||                        \
    defined(POK_NEEDS_BLACKBOARD_BLOCKING)
  if (!pok_blackboards[id].ready)
    return POK_ERRNO_EINVAL;
#endif
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  pok_ret_t rc = pok_sem_wait_apex(pok_blackboards[id].copy_lock, 0);
  if (rc != POK_ERRNO_OK)
    return rc;
#endif
  pok_blackboards[id].empty = TRUE;
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  rc = pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_STATE_SVC,
                    pok_blackboards[id].lock, POK_SMALL_EVENT_RESET);
  const pok_ret_t unlock = pok_sem_signal_apex(pok_blackboards[id].copy_lock);
  return rc == POK_ERRNO_OK ? unlock : rc;
#else
  return POK_ERRNO_OK;
#endif
}

pok_ret_t pok_blackboard_clear_apex(pok_blackboard_id_t id) {
  if (id >= POK_CONFIG_NB_BLACKBOARDS || !pok_blackboards[id].ready)
    return POK_ERRNO_EINVAL;

#if defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) ||                        \
    defined(POK_NEEDS_BLACKBOARD_BLOCKING)
  return pok_blackboard_clear(id);
#else
  /* The legacy event doubles as the lock for the message state. Clearing
   * changes that state without broadcasting to readers. */
  const pok_event_id_t event = pok_blackboards[id].lock;
  const pok_ret_t rc = pok_event_lock(event);
  if (rc != POK_ERRNO_OK)
    return rc;
  pok_blackboards[id].empty = TRUE;
  return pok_event_unlock(event);
#endif
}

#endif /* POK_NEEDS_BLACKBOARDS */
#endif
