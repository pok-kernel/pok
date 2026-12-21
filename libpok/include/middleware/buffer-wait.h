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

#ifndef POK_BUFFER_WAIT_H
#define POK_BUFFER_WAIT_H
#include <core/semaphore.h>
#include <core/time.h>
#include <middleware/buffer.h>

static inline pok_ret_t pok_buffer_acquire(pok_sem_id_t count,
                                           pok_sem_id_t copy_lock,
                                           uint64_t timeout,
                                           pok_ret_t unavailable, bool_t apex) {
  const bool_t finite = timeout && timeout != ~(uint64_t)0;
  pok_time_t started = 0;
  if (finite && pok_time_get(&started) != POK_ERRNO_OK)
    return POK_ERRNO_EINVAL;
  pok_ret_t ret;
  if (!timeout)
    ret = apex ? pok_sem_trywait_buffer(count) : pok_sem_trywait(count);
  else if (apex)
    ret = pok_sem_wait_buffer(count, finite ? timeout : 0);
  else
    ret = pok_sem_wait_apex(count, finite ? timeout : 0);
  if (ret != POK_ERRNO_OK)
    return timeout ? ret : unavailable;
#if defined(POK_APEX_BUFFER_COPY_WAITER_PROBE) &&                              \
    defined(POK_APEX_BUFFER_STOP_BEFORE_COPY_PROBE)
  extern void pok_buffer_test_before_copy_lock(void);
  pok_buffer_test_before_copy_lock();
#endif
  if (finite) {
    pok_time_t now;
    ret = pok_time_get(&now);
    if (ret == POK_ERRNO_OK) {
      const uint64_t elapsed = apex ? now - started : (now - started) / 1000;
      if (elapsed >= timeout)
        ret = apex ? pok_sem_trywait(copy_lock) : POK_ERRNO_TIMEOUT;
      else if (apex)
        ret = pok_sem_wait_apex_ns(copy_lock, timeout - elapsed);
      else
        ret = pok_sem_wait_apex(copy_lock, timeout - elapsed);
      if (apex && ret == POK_ERRNO_UNAVAILABLE)
        ret = POK_ERRNO_TIMEOUT;
    }
  } else
    ret =
        timeout ? pok_sem_wait_apex(copy_lock, 0) : pok_sem_trywait(copy_lock);
  if (ret != POK_ERRNO_OK) {
    pok_sem_signal_apex(count);
    return timeout ? ret : unavailable;
  }
  return POK_ERRNO_OK;
}
#endif
