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
#ifdef POK_NEEDS_BUFFERS

#include <core/event.h>
#ifdef POK_NEEDS_BUFFER_BLOCKING
#include <core/semaphore.h>
#endif
#include <core/time.h>
#include <errno.h>
#include <libc/string.h>
#include <middleware/buffer.h>
#include <types.h>

extern pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];
extern char *pok_buffers_names[POK_CONFIG_NB_BUFFERS];
pok_size_t pok_buffers_data_index = 0;

static pok_ret_t buffer_create(char *name, pok_port_size_t size,
                               pok_port_size_t msg_size,
                               pok_queueing_discipline_t discipline,
                               pok_buffer_id_t *id, bool_t apex_slots) {
  uint8_t n;
  pok_ret_t ret;

  for (n = 0; n < POK_CONFIG_NB_BUFFERS; n++) {
    if (streq(name, pok_buffers_names[n])) {
      if (pok_buffers[n].ready == TRUE) {
        return POK_ERRNO_READY;
      }

      bool_t check_storage = apex_slots;
#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
      check_storage = TRUE;
#endif
      if (check_storage &&
          (!msg_size || !size || size % msg_size ||
           pok_buffers_data_index > POK_BUFFER_STORAGE_CAPACITY ||
           size > POK_BUFFER_STORAGE_CAPACITY - pok_buffers_data_index))
        return POK_ERRNO_EINVAL;

#ifdef POK_NEEDS_BUFFER_BLOCKING
      const pok_sem_value_t capacity = size / msg_size;
      ret = pok_sem_create(&pok_buffers[n].copy_lock, 1, 1, discipline);
      if (ret == POK_ERRNO_OK)
        ret = pok_sem_create(&pok_buffers[n].items, 0, capacity, discipline);
      if (ret == POK_ERRNO_OK)
        ret = pok_sem_create(&pok_buffers[n].slots, capacity, capacity,
                             discipline);
#else
      ret = pok_event_create(&pok_buffers[n].lock);
#endif

      if (ret != POK_ERRNO_OK) {
        return ret;
      }

      pok_buffers[n].index = pok_buffers_data_index;
#ifdef POK_NEEDS_ARINC653_BUFFER
      pok_buffers[n].apex_slots = apex_slots;
      pok_buffers[n].ring.message_count = 0;
#endif
      pok_buffers[n].ready = TRUE;
      pok_buffers[n].ring.empty = TRUE;
      pok_buffers[n].size = size;
      pok_buffers[n].msgsize = msg_size;
      pok_buffers[n].waiting_processes = 0;
      pok_buffers[n].ring.off_e = 0;
      pok_buffers[n].ring.off_b = 0;
      pok_buffers[n].discipline = discipline;

      pok_buffers_data_index = pok_buffers_data_index + size;

      *id = n;

      return POK_ERRNO_OK;
    }
  }

  return POK_ERRNO_EINVAL;
}

pok_ret_t pok_buffer_create(char *name, pok_port_size_t size,
                            pok_port_size_t msg_size,
                            pok_queueing_discipline_t discipline,
                            pok_buffer_id_t *id) {
  return buffer_create(name, size, msg_size, discipline, id, FALSE);
}

#ifdef POK_NEEDS_ARINC653_BUFFER
pok_ret_t pok_buffer_create_apex(char *name, pok_port_size_t size,
                                 pok_port_size_t msg_size,
                                 pok_queueing_discipline_t discipline,
                                 pok_buffer_id_t *id) {
  return buffer_create(name, size, msg_size, discipline, id, TRUE);
}
#endif

#endif /* POK_NEEDS_BUFFERS */
#endif /* POK_NEEDS_MIDDLEWARE */
