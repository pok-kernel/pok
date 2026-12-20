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

#include <core/dependencies.h>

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
extern char pok_blackboards_data[1024];

pok_ret_t pok_blackboard_display(const pok_blackboard_id_t id,
                                 const void *message,
                                 const pok_port_size_t len) {

  if (id >= POK_CONFIG_NB_BLACKBOARDS) {
    return POK_ERRNO_EINVAL;
  }

  if (message == NULL) {
    return POK_ERRNO_EINVAL;
  }

  if (len > pok_blackboards[id].size) {
    return POK_ERRNO_SIZE;
  }

  if (pok_blackboards[id].ready != TRUE) {
    return POK_ERRNO_EINVAL;
  }

#if !defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) &&                       \
    !defined(POK_NEEDS_BLACKBOARD_BLOCKING)
  pok_event_lock(pok_blackboards[id].lock);
#endif

#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  pok_ret_t rc = pok_sem_wait_apex(pok_blackboards[id].copy_lock, 0);
  if (rc != POK_ERRNO_OK)
    return rc;
#endif
  memcpy(&pok_blackboards_data[pok_blackboards[id].index], message, len);
  pok_blackboards[id].empty = FALSE;

#if defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) ||                        \
    defined(POK_NEEDS_BLACKBOARD_BLOCKING)
  pok_blackboards[id].length = len;
#else
  pok_event_unlock(pok_blackboards[id].lock);
  pok_event_broadcast(pok_blackboards[id].lock);
#endif

#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  rc = pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_STATE_SVC,
                    pok_blackboards[id].lock, POK_SMALL_EVENT_SET);
  const pok_ret_t unlock = pok_sem_signal_apex(pok_blackboards[id].copy_lock);
  return rc == POK_ERRNO_OK ? unlock : rc;
#else
  return POK_ERRNO_OK;
#endif
}

#endif
#endif
