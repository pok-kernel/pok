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
#include <core/time.h>
#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
#include <core/apex-event.h>
#include <core/semaphore.h>
#endif
#include <errno.h>
#include <libc/string.h>
#include <middleware/blackboard.h>
#include <types.h>

extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];
extern char pok_blackboards_data[1024];

static pok_ret_t blackboard_read(const pok_blackboard_id_t id,
                                 const uint64_t timeout, void *data,
                                 pok_port_size_t *len, bool_t apex) {
  if (id >= POK_CONFIG_NB_BLACKBOARDS) {
    return POK_ERRNO_EINVAL;
  }

  if (data == NULL) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_blackboards[id].ready != TRUE) {
    return POK_ERRNO_EINVAL;
  }

#ifdef POK_NEEDS_BLACKBOARD_BLOCKING
  if (!len || (!apex && timeout != ~(uint64_t)0 && timeout > 0xffffffffu))
    return POK_ERRNO_EINVAL;
  const bool_t finite = timeout != 0 && timeout != ~(uint64_t)0;
  pok_time_t started = 0;
  if (finite && pok_time_get(&started) != POK_ERRNO_OK)
    return POK_ERRNO_EINVAL;
  if (apex && finite &&
      (started > 0x7fffffffffffffffULL ||
       timeout > 0x7fffffffffffffffULL - started))
    return POK_ERRNO_EINVAL;
  const pok_blackboard_t *board = &pok_blackboards[id];
  bool_t granted = FALSE;
  for (;;) {
    uint64_t remaining = 0;
    if (finite && !granted) {
      pok_time_t now;
      if (pok_time_get(&now) != POK_ERRNO_OK)
        return POK_ERRNO_EINVAL;
      const uint64_t elapsed = apex ? now - started : (now - started) / 1000;
      if (elapsed >= timeout && !apex)
        return POK_ERRNO_TIMEOUT;
      remaining = elapsed < timeout ? timeout - elapsed : 0;
    }
    pok_ret_t rc;
    if (timeout == 0 || (apex && finite && !remaining && !granted)) {
      rc = pok_sem_trywait(board->copy_lock);
      if (apex && finite && rc == POK_ERRNO_UNAVAILABLE)
        rc = POK_ERRNO_TIMEOUT;
    } else if (apex)
      rc = pok_sem_wait_apex_ns(board->copy_lock, remaining);
    else
      rc = pok_sem_wait_apex(board->copy_lock, remaining);
    if (rc != POK_ERRNO_OK)
      return rc;
    const bool_t empty = board->empty && !granted;
    if (!empty) {
      *len = board->length;
      memcpy(data, &pok_blackboards_data[board->index], *len);
    }
    rc = pok_sem_signal_apex(board->copy_lock);
    if (rc != POK_ERRNO_OK || !empty)
      return rc;
    if (timeout == 0)
      return POK_ERRNO_EMPTY;
    if (!apex && finite) {
      pok_time_t now;
      if (pok_time_get(&now) != POK_ERRNO_OK)
        return POK_ERRNO_EINVAL;
      const uint64_t elapsed = (now - started) / 1000;
      if (elapsed >= timeout)
        return POK_ERRNO_TIMEOUT;
      remaining = timeout - elapsed;
    }
    uint64_t time = apex ? (finite ? started + timeout : 0) : remaining * 1000;
    rc = pok_event_apex_operation(board->lock,
                                  apex ? LOCKOBJ_OPERATION_EVENT_APEX_WAIT_UNTIL
                                       : LOCKOBJ_OPERATION_EVENT_APEX_WAIT,
                                  &time);
    if (rc != POK_ERRNO_OK)
      return rc;
    /* A successful APEX event wait grants the last displayed message even
     * if CLEAR ran before this reader reacquired the copy lock. */
    granted = apex;
  }
#elif defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL)
  (void)apex;
  if (timeout != 0 || !len)
    return POK_ERRNO_EINVAL;
  if (pok_blackboards[id].empty)
    return POK_ERRNO_EMPTY;
  *len = pok_blackboards[id].length;
  memcpy(data, &pok_blackboards_data[pok_blackboards[id].index], *len);
  return POK_ERRNO_OK;
#else
  const pok_event_id_t event = pok_blackboards[id].lock;
  const bool_t infinite = timeout == ~(uint64_t)0;
  pok_time_t started = 0;
  uint64_t deadline = 0;
  pok_ret_t ret;
  if (timeout != 0 && !infinite) {
    ret = apex ? pok_event_apex_deadline(event, timeout, &deadline)
               : pok_time_get(&started);
    if (ret != POK_ERRNO_OK)
      return ret;
  }

  ret = pok_event_lock(event);
  if (ret != POK_ERRNO_OK)
    return ret;
  while (pok_blackboards[id].empty) {
    if (timeout == 0) {
      pok_event_unlock(event);
      return POK_ERRNO_EMPTY;
    }
    uint64_t remaining = 0;
    if (!infinite && !apex) {
      pok_time_t now;
      ret = pok_time_get(&now);
      if (ret != POK_ERRNO_OK) {
        pok_event_unlock(event);
        return ret;
      }
      const uint64_t elapsed = (now - started) / 1000;
      if (elapsed >= timeout) {
        pok_event_unlock(event);
        return POK_ERRNO_TIMEOUT;
      }
      remaining = timeout - elapsed;
    }
    ret = apex ? pok_event_wait_apex_until(event, deadline)
               : pok_event_wait(event, remaining);
    if (ret != POK_ERRNO_OK) {
      pok_event_unlock(event);
      return ret;
    }
    if (apex)
      break; /* The display grants a read even if the board is now empty. */
  }

  const pok_port_size_t length =
      apex ? pok_blackboards[id].length : pok_blackboards[id].size;
  memcpy(data, &pok_blackboards_data[pok_blackboards[id].index], length);
  pok_event_unlock(event);
  *len = length;

  return POK_ERRNO_OK;
#endif
}

pok_ret_t pok_blackboard_read(pok_blackboard_id_t id, uint64_t timeout,
                              void *data, pok_port_size_t *len) {
  return blackboard_read(id, timeout, data, len, FALSE);
}

pok_ret_t pok_blackboard_read_apex(pok_blackboard_id_t id, uint64_t timeout,
                                   void *data, pok_port_size_t *len) {
  return blackboard_read(id, timeout, data, len, TRUE);
}

#endif
#endif
