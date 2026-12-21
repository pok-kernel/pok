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

#ifdef POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE
extern void pok_buffer_test_before_copy(void);
#endif
#ifdef POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE
extern void pok_buffer_test_before_publish(void);
#endif

extern pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];
extern char pok_buffers_data[POK_BUFFER_STORAGE_CAPACITY];

static pok_ret_t buffer_receive(const pok_buffer_id_t id,
                                const uint64_t timeout, void *data,
                                pok_port_size_t *len, bool_t apex) {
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

#ifdef POK_NEEDS_BUFFER_BLOCKING
  if (!len)
    return POK_ERRNO_EINVAL;
  ret = pok_buffer_acquire(pok_buffers[id].items, pok_buffers[id].copy_lock,
                           timeout, POK_ERRNO_EMPTY, apex);
  if (ret != POK_ERRNO_OK)
    return ret;
#ifdef POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE
  pok_buffer_test_before_copy();
#endif
#elif defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  (void)apex;
  (void)ret;
  if (timeout != 0 || len == NULL)
    return POK_ERRNO_EINVAL;
  if (pok_buffers[id].ring.empty)
    return POK_ERRNO_EMPTY;
#else
  const uint64_t apex_timeout = timeout == ~(uint64_t)0 ? 0 : timeout;
  uint64_t deadline = 0;
  if (apex && apex_timeout) {
    ret =
        pok_event_apex_deadline(pok_buffers[id].lock, apex_timeout, &deadline);
    if (ret != POK_ERRNO_OK)
      return ret;
  }
  pok_event_lock(pok_buffers[id].lock);

  while (pok_buffers[id].ring.empty == TRUE) {
    if (timeout == 0) {
      pok_event_unlock(pok_buffers[id].lock);
      return POK_ERRNO_EMPTY;
    } else {
      ret = apex ? pok_event_wait_apex_until(pok_buffers[id].lock, deadline)
                 : pok_event_wait(pok_buffers[id].lock, timeout);
      if (ret != POK_ERRNO_OK) {
        pok_event_unlock(pok_buffers[id].lock);
        return ret;
      }
    }
  }

#endif

#ifdef POK_NEEDS_BUFFER_BLOCKING
  if (apex) {
    ret = pok_sem_begin_buffer_copy(pok_buffers[id].copy_lock,
                                    &pok_buffers[id].ring);
    if (ret != POK_ERRNO_OK)
      return ret;
  }
#endif

  const pok_port_size_t slot =
      pok_buffers[id].index + pok_buffers[id].ring.off_b;
  pok_port_size_t size = pok_buffers[id].msgsize;
#ifdef POK_NEEDS_ARINC653_BUFFER
  if (pok_buffers[id].apex_slots)
    size = pok_buffer_slot_lengths[slot];
#endif
  memcpy(data, &pok_buffers_data[slot], size);
  pok_buffers[id].ring.off_b =
      (pok_buffers[id].ring.off_b + pok_buffers[id].msgsize) %
      pok_buffers[id].size;
  if (pok_buffers[id].ring.off_b == pok_buffers[id].ring.off_e) {
    pok_buffers[id].ring.empty = TRUE;
  }

  pok_buffers[id].ring.full = FALSE;
#ifdef POK_NEEDS_ARINC653_BUFFER
  if (pok_buffers[id].apex_slots)
    --pok_buffers[id].ring.message_count;
#endif

  *len = size;

#ifdef POK_NEEDS_BUFFER_BLOCKING
  if (apex) {
#if defined(POK_APEX_BUFFER_COPY_WAITER_PROBE) &&                              \
    defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE)
    extern void pok_buffer_test_before_staging(void);
    pok_buffer_test_before_staging();
#endif
#ifdef POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE
    pok_buffer_test_before_publish();
#endif
    ret = pok_sem_stage_buffer_publication(pok_buffers[id].slots,
                                           pok_buffers[id].copy_lock);
    if (ret != POK_ERRNO_OK)
      return ret;
#if defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE) &&                      \
    !defined(POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE)
    pok_buffer_test_before_publish();
#endif
    ret = pok_sem_complete_buffer(pok_buffers[id].slots,
                                  pok_buffers[id].copy_lock);
    return ret;
  }
  ret = pok_sem_signal_apex(pok_buffers[id].slots);
  const pok_ret_t release = pok_sem_signal_apex(pok_buffers[id].copy_lock);
  return ret == POK_ERRNO_OK ? release : ret;
#elif !defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  pok_event_unlock(pok_buffers[id].lock);

  pok_event_broadcast(pok_buffers[id].lock);
#endif

  return POK_ERRNO_OK;
}

pok_ret_t pok_buffer_receive(pok_buffer_id_t id, uint64_t timeout, void *data,
                             pok_port_size_t *len) {
  return buffer_receive(id, timeout, data, len, FALSE);
}

pok_ret_t pok_buffer_receive_apex(pok_buffer_id_t id, uint64_t timeout,
                                  void *data, pok_port_size_t *len) {
  return buffer_receive(id, timeout, data, len, TRUE);
}

#endif /* POK_NEEDS_BUFFERS */
#endif
