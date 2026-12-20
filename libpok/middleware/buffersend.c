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
#include <core/time.h>
#include <errno.h>
#include <libc/string.h>
#include <middleware/buffer.h>
#ifdef POK_NEEDS_BUFFER_BLOCKING
#include <middleware/buffer-wait.h>
#endif
#include <types.h>

extern pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];
extern char pok_buffers_data[POK_BUFFER_STORAGE_CAPACITY];

static pok_ret_t buffer_send(const pok_buffer_id_t id, const void *data,
                             const pok_port_size_t len, const uint64_t timeout,
                             bool_t apex) {
  pok_ret_t ret;

  if (id >= POK_CONFIG_NB_BUFFERS) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_buffers[id].ready == FALSE) {
    return POK_ERRNO_EINVAL;
  }

  if (data == NULL) {
    return POK_ERRNO_EINVAL;
  }

  if (len <= 0) {
    return POK_ERRNO_EINVAL;
  }

  if (len > (pok_buffers[id].size * pok_buffers[id].msgsize)) {
    return POK_ERRNO_EINVAL;
  }

#ifdef POK_NEEDS_BUFFER_BLOCKING
  (void)apex;
  if (len != pok_buffers[id].msgsize)
    return POK_ERRNO_EINVAL;
  ret = pok_buffer_acquire(pok_buffers[id].slots, pok_buffers[id].copy_lock,
                           timeout, POK_ERRNO_FULL);
  if (ret != POK_ERRNO_OK)
    return ret;
#elif defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  (void)apex;
  (void)ret;
  if (timeout != 0 || len != pok_buffers[id].msgsize)
    return POK_ERRNO_EINVAL;
  if (pok_buffers[id].full)
    return POK_ERRNO_FULL;
#else
  pok_event_lock(pok_buffers[id].lock);

  while (pok_buffers[id].full) {
    if (timeout == 0) {
      pok_event_unlock(pok_buffers[id].lock);
      return POK_ERRNO_FULL;
    } else {
      ret = apex ? pok_event_wait_apex(pok_buffers[id].lock, timeout)
                 : pok_event_wait(pok_buffers[id].lock, timeout);
      if (ret != POK_ERRNO_OK) {
        pok_event_unlock(pok_buffers[id].lock);
        return ret;
      }
    }
  }

#endif

  memcpy(&pok_buffers_data[pok_buffers[id].index + pok_buffers[id].off_e], data,
         len);
  pok_buffers[id].off_e = (pok_buffers[id].off_e + len) % pok_buffers[id].size;

  if (pok_buffers[id].off_e == pok_buffers[id].off_b) {
    pok_buffers[id].full = TRUE;
  }

  pok_buffers[id].empty = FALSE;

#ifdef POK_NEEDS_BUFFER_BLOCKING
  ret = pok_sem_signal_apex(pok_buffers[id].items);
  const pok_ret_t release = pok_sem_signal_apex(pok_buffers[id].copy_lock);
  return ret == POK_ERRNO_OK ? release : ret;
#elif !defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  pok_event_unlock(pok_buffers[id].lock);

  pok_event_broadcast(pok_buffers[id].lock);
#endif

  return POK_ERRNO_OK;
}

pok_ret_t pok_buffer_send(pok_buffer_id_t id, const void *data,
                          pok_port_size_t len, uint64_t timeout) {
  return buffer_send(id, data, len, timeout, FALSE);
}

pok_ret_t pok_buffer_send_apex(pok_buffer_id_t id, const void *data,
                               pok_port_size_t len, uint64_t timeout) {
  return buffer_send(id, data, len, timeout, TRUE);
}

#endif /* POK_NEEDS_BUFFERS */
#endif
