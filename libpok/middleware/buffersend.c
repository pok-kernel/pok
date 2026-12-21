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

#if defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE) ||                         \
    defined(POK_APEX_BUFFER_COPY_WAITER_PROBE)
void pok_buffer_test_before_copy(void);
#endif
#ifdef POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE
void pok_buffer_test_after_publish(void);
#endif

#ifdef POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE
void pok_buffer_test_before_publish(void);
#endif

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

  if (len == 0 || (apex && len > pok_buffers[id].msgsize)) {
    return POK_ERRNO_EINVAL;
  }

  if (len > (pok_buffers[id].size * pok_buffers[id].msgsize)) {
    return POK_ERRNO_EINVAL;
  }

  bool_t variable_slots = FALSE;
#ifdef POK_NEEDS_ARINC653_BUFFER
  variable_slots = pok_buffers[id].apex_slots;
  if (variable_slots && len > pok_buffers[id].msgsize)
    return POK_ERRNO_EINVAL;
#endif

#ifdef POK_NEEDS_BUFFER_BLOCKING
  if (!variable_slots && len != pok_buffers[id].msgsize)
    return POK_ERRNO_EINVAL;
  ret = pok_buffer_acquire(pok_buffers[id].slots, pok_buffers[id].copy_lock,
                           timeout, POK_ERRNO_FULL, apex);
  if (ret != POK_ERRNO_OK)
    return ret;
#if defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE) ||                         \
    defined(POK_APEX_BUFFER_COPY_WAITER_PROBE)
  pok_buffer_test_before_copy();
#endif
#elif defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  (void)ret;
  if (timeout != 0 || (!variable_slots && len != pok_buffers[id].msgsize))
    return POK_ERRNO_EINVAL;
  if (pok_buffers[id].ring.full)
    return POK_ERRNO_FULL;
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

  while (pok_buffers[id].ring.full) {
    if (timeout == 0) {
      pok_event_unlock(pok_buffers[id].lock);
      return POK_ERRNO_FULL;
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
      pok_buffers[id].index + pok_buffers[id].ring.off_e;
  memcpy(&pok_buffers_data[slot], data, len);
#ifdef POK_NEEDS_ARINC653_BUFFER
  if (variable_slots)
    pok_buffer_slot_lengths[slot] = len;
#endif
  const pok_port_size_t stride = variable_slots ? pok_buffers[id].msgsize : len;
  pok_buffers[id].ring.off_e =
      (pok_buffers[id].ring.off_e + stride) % pok_buffers[id].size;

  if (pok_buffers[id].ring.off_e == pok_buffers[id].ring.off_b) {
    pok_buffers[id].ring.full = TRUE;
  }

  pok_buffers[id].ring.empty = FALSE;
#ifdef POK_NEEDS_ARINC653_BUFFER
  if (pok_buffers[id].apex_slots)
    ++pok_buffers[id].ring.message_count;
#endif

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
    ret = pok_sem_stage_buffer_publication(pok_buffers[id].items,
                                           pok_buffers[id].copy_lock);
    if (ret != POK_ERRNO_OK)
      return ret;
#if defined(POK_APEX_BUFFER_STOP_BEFORE_PUBLISH_PROBE) &&                      \
    !defined(POK_APEX_BUFFER_STOP_BEFORE_STAGING_PROBE)
    pok_buffer_test_before_publish();
#endif
    ret = pok_sem_complete_buffer(pok_buffers[id].items,
                                  pok_buffers[id].copy_lock);
#ifdef POK_APEX_BUFFER_STOP_AFTER_PUBLISH_PROBE
    if (ret == POK_ERRNO_OK)
      pok_buffer_test_after_publish();
#endif
    return ret;
  }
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
