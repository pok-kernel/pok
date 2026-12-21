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

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];
extern pok_queue_t pok_queue;

pok_ret_t pok_port_queueing_send(const pok_port_id_t id, const void *data,
                                 const pok_port_size_t len, uint64_t timeout) {
  pok_lockobj_lockattr_t lockattr;
  (void)lockattr;

  pok_ret_t ret;

  if (id > POK_CONFIG_NB_PORTS) {
    return POK_ERRNO_EINVAL;
  }

  if (len <= 0) {
    return POK_ERRNO_SIZE;
  }

  if (data == NULL) {
    return POK_ERRNO_EINVAL;
  }

  if (!pok_own_port(POK_SCHED_CURRENT_PARTITION, id)) {
    return POK_ERRNO_PORT;
  }

  if (pok_ports[id].ready != TRUE) {
    return POK_ERRNO_PORT;
  }

  const bool_t framed = pok_ports[id].max_message_size != 0;
  if (len > (framed ? pok_ports[id].max_message_size : pok_ports[id].size)) {
    return POK_ERRNO_SIZE;
  }

  if (pok_ports[id].direction != POK_PORT_DIRECTION_OUT) {
    return POK_ERRNO_DIRECTION;
  }

  if (pok_ports[id].partition != POK_SCHED_CURRENT_PARTITION) {
    return POK_ERRNO_EPERM;
  }

  if (pok_ports[id].kind != POK_PORT_KIND_QUEUEING) {
    return POK_ERRNO_KIND;
  }

  ret = pok_lockobj_lock(&pok_ports[id].lock, NULL);

  if (ret != POK_ERRNO_OK) {
    return ret;
  }

  const bool_t infinite = framed && timeout == ~(uint64_t)0;
  const uint64_t now = POK_GETTICK();
  uint64_t deadline;
  if (!framed)
    deadline = timeout > ~(uint64_t)0 - now ? ~(uint64_t)0 : now + timeout;
  else if (!pok_apex_framed_deadline(now, timeout, &deadline)) {
    pok_lockobj_unlock(&pok_ports[id].lock, NULL);
    return POK_ERRNO_EINVAL;
  }

#if POK_CONFIG_NB_PROCESSORS == 1
  if (framed)
    pok_port_queueing_framed_grant(&pok_ports[id]);
#endif
  while ((framed ? pok_ports[id].full : len > pok_port_available_size(id))
#if POK_CONFIG_NB_PROCESSORS == 1
         || (framed && pok_port_queueing_framed_reserved(&pok_ports[id]))
#endif
  ) {
    if (!framed && timeout == 0) {
      pok_lockobj_unlock(&pok_ports[id].lock, NULL);
      return POK_ERRNO_FULL;
    } else {
      const uint64_t now = timeout ? POK_GETTICK() : 0;
      if (framed) {
        ret = pok_apex_framed_wait_check(timeout, deadline, now);
        if (ret != POK_ERRNO_OK) {
          pok_lockobj_unlock(&pok_ports[id].lock, NULL);
          return ret == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_FULL : ret;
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
        return (ret);
      }
    }
  }

  if (framed) {
    ret = pok_port_queueing_framed_write(&pok_ports[id], data, len);
#if POK_CONFIG_NB_PROCESSORS == 1
    pok_port_queueing_framed_release(&pok_ports[id]);
#endif
    if (ret != POK_ERRNO_OK) {
      pok_lockobj_unlock(&pok_ports[id].lock, NULL);
      return ret;
    }
  } else {
    pok_port_write(id, data, len);
  }

  pok_ports[id].must_be_flushed = TRUE;

  ret = pok_lockobj_unlock(&pok_ports[id].lock, NULL);

  if (ret != POK_ERRNO_OK) {
    return ret;
  }
  return POK_ERRNO_OK;
}

#endif
