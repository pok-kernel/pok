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

#ifndef POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL
  pok_event_lock(pok_blackboards[id].lock);
#endif

  memcpy(&pok_blackboards_data[pok_blackboards[id].index], message, len);
  pok_blackboards[id].empty = FALSE;

#ifdef POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL
  pok_blackboards[id].length = len;
#else
  pok_event_unlock(pok_blackboards[id].lock);
  pok_event_broadcast(pok_blackboards[id].lock);
#endif

  return POK_ERRNO_OK;
}

#endif
#endif
