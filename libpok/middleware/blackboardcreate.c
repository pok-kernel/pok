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
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
#include <core/semaphore.h>
#endif
#include <errno.h>
#include <libc/string.h>
#include <middleware/blackboard.h>
#include <types.h>

extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];
extern char *pok_blackboards_names[POK_CONFIG_NB_BLACKBOARDS];
pok_size_t pok_blackboards_data_index = 0;

static pok_ret_t blackboard_create(char *name, pok_port_size_t msg_size,
                                   pok_blackboard_id_t *id, bool_t apex) {
  pok_ret_t ret;
  uint8_t n;

  for (n = 0; n < POK_CONFIG_NB_BLACKBOARDS; n++) {
    if (streq(name, pok_blackboards_names[n])) {
      if (pok_blackboards[n].ready == TRUE) {
        return POK_ERRNO_READY;
      }

#if defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) ||                        \
    defined(POK_NEEDS_BLACKBOARD_BLOCKING)
      apex = TRUE; /* These profiles also bound native allocations. */
#endif
      if (apex && (!msg_size || pok_blackboards_data_index > 1024 ||
                   msg_size > 1024 - pok_blackboards_data_index))
        return POK_ERRNO_EINVAL;
      ret = pok_event_create(&pok_blackboards[n].lock);

      if (ret != POK_ERRNO_OK) {
        return ret;
      }

#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
      ret = pok_sem_create(&pok_blackboards[n].copy_lock, 1, 1,
                           POK_QUEUEING_DISCIPLINE_FIFO);
      if (ret != POK_ERRNO_OK)
        return ret;
#endif
      pok_blackboards[n].ready = TRUE;
      pok_blackboards[n].empty = TRUE;
      pok_blackboards[n].index = pok_blackboards_data_index;
      pok_blackboards[n].waiting_processes = 0;
      pok_blackboards[n].size = msg_size;
      *id = n;
      pok_blackboards_data_index = pok_blackboards_data_index + msg_size;
      return POK_ERRNO_OK;
    }
  }

  return POK_ERRNO_EINVAL;
}

pok_ret_t pok_blackboard_create(char *name, pok_port_size_t msg_size,
                                pok_blackboard_id_t *id) {
  return blackboard_create(name, msg_size, id, FALSE);
}

pok_ret_t pok_blackboard_create_apex(char *name, pok_port_size_t msg_size,
                                     pok_blackboard_id_t *id) {
  return blackboard_create(name, msg_size, id, TRUE);
}

#endif /* POK_NEEDS_BLACKBOARDS */
#endif /* POK_NEEDS_MIDDLEWARE */
