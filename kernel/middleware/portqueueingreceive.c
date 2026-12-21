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

#ifdef POK_NEEDS_PORTS_QUEUEING

#include <core/apex-period-time.h>
#include <core/thread.h>
#include <errno.h>
#include <types.h>

#include <core/apex-blocking.h>
#include <core/lockobj.h>
#include <core/sched.h>
#include <core/time.h>

#include <middleware/port.h>
#include <middleware/queue.h>

#include <libc.h>

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];

pok_ret_t pok_port_queueing_receive(const pok_port_id_t id, uint64_t timeout,
                                    const pok_port_size_t maxlen, void *data,
                                    pok_port_size_t *len) {

  pok_port_size_t clen;
  pok_port_size_t rlen;
  pok_port_size_t toclean;
  pok_ret_t ret;

  pok_lockobj_lockattr_t lockattr;
  (void)lockattr;

  *len = 0;
  if (maxlen <= 0) {
    return POK_ERRNO_EINVAL;
  }

  if (id > POK_CONFIG_NB_PORTS) {
    return POK_ERRNO_EINVAL;
  }

  if (!pok_own_port(POK_SCHED_CURRENT_PARTITION, id)) {
    return POK_ERRNO_PORT;
  }

  if (pok_ports[id].ready != TRUE) {

    return POK_ERRNO_PORT;
  }

  if (pok_ports[id].kind != POK_PORT_KIND_QUEUEING) {
    return POK_ERRNO_KIND;
  }

  if (pok_ports[id].direction != POK_PORT_DIRECTION_IN) {
    return POK_ERRNO_DIRECTION;
  }

  const bool_t framed = pok_ports[id].max_message_size != 0;
  toclean = maxlen;
  if (toclean > pok_ports[id].size) {
    toclean = pok_ports[id].size;
  }

  /* Make sure we clean the data buffer before */
  if (!framed)
    memset(data, '\0', toclean);

  /*
   * TODO : check that the partition has the right
   * to receive anything
   */

  const bool_t infinite = framed && timeout == ~(uint64_t)0;
  const uint64_t now = POK_GETTICK();
  uint64_t deadline;
  if (!framed)
    deadline = timeout > ~(uint64_t)0 - now ? ~(uint64_t)0 : now + timeout;
  else if (!pok_apex_framed_deadline(now, timeout, &deadline)) {
    return POK_ERRNO_EINVAL;
  }

  ret = pok_lockobj_lock(&pok_ports[id].lock, NULL);

  if (ret != POK_ERRNO_OK) {
    return ret;
  }
#if POK_CONFIG_NB_PROCESSORS == 1
  if (framed)
    pok_port_queueing_framed_grant(&pok_ports[id]);
#endif
  while ((pok_ports[id].empty == TRUE)
#if POK_CONFIG_NB_PROCESSORS == 1
         || (framed && pok_port_queueing_framed_reserved(&pok_ports[id]))
#endif
  ) {
    if (!framed && timeout == 0) {
      pok_lockobj_unlock(&pok_ports[id].lock, NULL);
      return POK_ERRNO_EMPTY;
    } else {
      const uint64_t now = timeout ? POK_GETTICK() : 0;
      if (framed) {
        ret = pok_apex_framed_wait_check(timeout, deadline, now);
        if (ret != POK_ERRNO_OK) {
          pok_lockobj_unlock(&pok_ports[id].lock, NULL);
          return ret == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EMPTY : ret;
        }
      } else if (now >= deadline) {
        pok_lockobj_unlock(&pok_ports[id].lock, NULL);
        return POK_ERRNO_TIMEOUT;
      }
      const uint64_t wait = infinite ? 0 : deadline - now;
#if defined(POK_ARCH_SPARC) && POK_CONFIG_NB_PROCESSORS == 1
      if (framed) {
        const uint32_t tid = POK_SCHED_CURRENT_THREAD;
        pok_threads[tid].apex_framed_queue_pending = TRUE;
        ret = pok_lockobj_eventwait_framed_until(&pok_ports[id].lock,
                                                 infinite ? 0 : deadline);
        if (!pok_threads[tid].apex_event_pending) {
          pok_threads[tid].apex_framed_queue_pending = FALSE;
          pok_lockobj_unlock(&pok_ports[id].lock, NULL);
          return ret;
        }
        /* The trap exit supplies timeout or retry when this thread runs. */
        return POK_ERRNO_TIMEOUT;
      }
#endif
#if POK_CONFIG_NB_PROCESSORS == 1
      ret = framed ? pok_lockobj_eventwait_framed_until(&pok_ports[id].lock,
                                                        infinite ? 0 : deadline)
                   : pok_lockobj_eventwait(&pok_ports[id].lock, wait);
#else
      ret = pok_lockobj_eventwait(&pok_ports[id].lock, wait);
#endif
      if (ret != POK_ERRNO_OK) {
        pok_lockobj_unlock(&pok_ports[id].lock, NULL);
        return ret;
      }
    }
  }

  if (framed) {
    ret = pok_port_queueing_framed_peek(&pok_ports[id], data, maxlen, len);
    if (ret == POK_ERRNO_OK)
      pok_port_queueing_framed_pop(&pok_ports[id]);
#if POK_CONFIG_NB_PROCESSORS == 1
    pok_port_queueing_framed_release(&pok_ports[id]);
#endif
    pok_lockobj_unlock(&pok_ports[id].lock, NULL);
    return ret;
  }

  clen = pok_port_consumed_size(id);

  if (maxlen > clen) {
    rlen = clen;
  } else {
    rlen = maxlen;
  }

  if (pok_port_get(id, data, rlen) == POK_ERRNO_OK) {
    *len = rlen;
  } else {
    *len = 0;
  }

  pok_lockobj_unlock(&pok_ports[id].lock, NULL);

  return POK_ERRNO_OK;
}

#endif
