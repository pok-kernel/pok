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

/**
 * \file    middleware/portutils.c
 * \date    2008-2009
 * \brief   Various functions for ports management.
 * \author  Julien Delange
 */

#if defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_PORTS_QUEUEING)

#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <core/time.h>
#include <libc.h>
#include <middleware/framed-ring.h>
#include <middleware/port.h>
#include <middleware/queue.h>
#include <types.h>

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];
extern pok_queue_t pok_queue;
extern uint8_t pok_current_partition;

pok_port_size_t pok_port_available_size(uint8_t pid) {
  if (pok_ports[pid].full == TRUE) {
    return 0;
  }

  if (pok_ports[pid].off_b < pok_ports[pid].off_e) {
    return (pok_ports[pid].off_b - pok_ports[pid].off_e);
  } else {
    return (pok_ports[pid].size - pok_ports[pid].off_e + pok_ports[pid].off_b);
  }
}

pok_port_size_t pok_port_consumed_size(uint8_t pid) {
  if (pok_ports[pid].empty == TRUE) {
    return 0;
  }

#ifdef POK_NEEDS_PORTS_SAMPLING
  if (pok_ports[pid].kind == POK_PORT_KIND_SAMPLING)
    return pok_ports[pid].sample.length;
#endif

  if (pok_ports[pid].off_b < pok_ports[pid].off_e) {
    return (pok_ports[pid].off_e - pok_ports[pid].off_b);
  } else {
    return (pok_ports[pid].size - pok_ports[pid].off_b + pok_ports[pid].off_e);
  }
}

pok_ret_t pok_port_get(const uint32_t pid, void *data,
                       const pok_port_size_t size) {

#ifdef POK_NEEDS_PORTS_QUEUEING
  pok_port_size_t tmp_size;
  pok_port_size_t tmp_size2;
#endif

  switch (pok_ports[pid].kind) {

#ifdef POK_NEEDS_PORTS_QUEUEING
  case POK_PORT_KIND_QUEUEING:
    if (pok_ports[pid].empty == TRUE) {
      return POK_ERRNO_EINVAL;
    }

    if (pok_ports[pid].size < size) {
      return POK_ERRNO_SIZE;
    }

    if ((pok_ports[pid].off_b + size) > pok_ports[pid].size) {
      tmp_size = pok_ports[pid].size - pok_ports[pid].off_b;
      memcpy(data, &pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_b],
             tmp_size);
      tmp_size2 = size - tmp_size;
      memcpy(data + tmp_size, &pok_queue.data[pok_ports[pid].index], tmp_size2);
    } else {
      memcpy(data, &pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_b],
             size);
    }

    pok_ports[pid].off_b = (pok_ports[pid].off_b + size) % pok_ports[pid].size;

    if (pok_ports[pid].off_b == pok_ports[pid].off_e) {
      pok_ports[pid].empty = TRUE;
      pok_ports[pid].full = FALSE;
    }

    return POK_ERRNO_OK;
#endif

#ifdef POK_NEEDS_PORTS_SAMPLING
  case POK_PORT_KIND_SAMPLING:
    return pok_sample_copy(
        &pok_ports[pid].sample, !pok_ports[pid].empty,
        &pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_b], data,
        size);
#endif

  default:
    return POK_ERRNO_EINVAL;
  }
}

pok_ret_t pok_port_write(const uint8_t pid, const void *data,
                         const pok_port_size_t size) {
#ifdef POK_NEEDS_PORTS_QUEUEING
  pok_port_size_t tmp_size;
  pok_port_size_t tmp_size2;
#endif

  switch (pok_ports[pid].kind) {
#ifdef POK_NEEDS_PORTS_QUEUEING
  case POK_PORT_KIND_QUEUEING:
    if (pok_ports[pid].full == TRUE) {
      return POK_ERRNO_SIZE;
    }

    if (size > pok_ports[pid].size) {
      return POK_ERRNO_SIZE;
    }

    if ((pok_ports[pid].off_e + size) > pok_ports[pid].size) {
      tmp_size = pok_ports[pid].size - pok_ports[pid].off_e;
      memcpy(&pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_e], data,
             tmp_size);

      tmp_size2 = size - tmp_size;
      memcpy(&pok_queue.data[pok_ports[pid].index], data + tmp_size, tmp_size2);
    } else {
      memcpy(&pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_e], data,
             size);
    }

    pok_ports[pid].off_e = (pok_ports[pid].off_e + size) % pok_ports[pid].size;

    if (pok_ports[pid].off_e == pok_ports[pid].off_b) {
      pok_ports[pid].full = TRUE;
    }

    pok_ports[pid].empty = FALSE;

    return POK_ERRNO_OK;
#endif

#ifdef POK_NEEDS_PORTS_SAMPLING
  case POK_PORT_KIND_SAMPLING: {
    pok_ret_t ret = pok_sample_publish(
        &pok_ports[pid].sample,
        &pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_e],
        pok_ports[pid].size, data, size, POK_GETTICK());
    if (ret == POK_ERRNO_OK)
      pok_ports[pid].empty = FALSE;
    return ret;
  }
#endif

  default:
    return POK_ERRNO_EINVAL;
  }
}

#ifdef POK_NEEDS_PORTS_QUEUEING
#if POK_CONFIG_NB_PROCESSORS == 1
void pok_port_queueing_framed_grant(pok_port_t *port) {
  if (port->framed_grant &&
      pok_threads[port->framed_grant - 1].apex_framed_grant != &port->lock) {
    port->framed_grant = 0;
    if (port->framed_cleared_grant) {
      port->off_b = port->off_e = 0;
      port->full = FALSE;
      port->empty = TRUE;
      port->framed_cleared_grant = FALSE;
    }
  }
  if (!port->framed_grant &&
      (port->direction == POK_PORT_DIRECTION_OUT ? !port->full : !port->empty))
    pok_lockobj_grant_framed(&port->lock, &port->framed_grant,
                             port->discipline);
}

bool_t pok_port_queueing_framed_reserved(const pok_port_t *port) {
  return port->framed_grant &&
         port->framed_grant != POK_SCHED_CURRENT_THREAD + 1;
}

void pok_port_queueing_framed_release(pok_port_t *port) {
  if (port->framed_grant == POK_SCHED_CURRENT_THREAD + 1) {
    port->framed_grant = 0;
    port->framed_cleared_grant = FALSE;
    POK_CURRENT_THREAD.apex_framed_grant = NULL;
  }
  pok_port_queueing_framed_grant(port);
}

void pok_port_queueing_framed_cancel(uint32_t tid) {
  pok_lockobj_t *lock = pok_threads[tid].apex_framed_grant;
  if (!lock)
    return;
  pok_threads[tid].apex_framed_grant = NULL;
  for (uint32_t p = 0; p < POK_CONFIG_NB_PORTS; ++p)
    if (&pok_ports[p].lock == lock) {
      pok_port_queueing_framed_grant(&pok_ports[p]);
      break;
    }
}
void pok_port_queueing_framed_restart(pok_partition_id_t pid) {
  const pok_partition_t *part = &pok_partitions[pid];
  for (uint32_t p = 0; p < POK_CONFIG_NB_PORTS; ++p) {
    pok_port_t *port = &pok_ports[p];
    if (port->partition != pid || port->kind != POK_PORT_KIND_QUEUEING ||
        !port->max_message_size)
      continue;

    /* Unlink all old waiters before releasing the old grant. Otherwise its
     * release could wake another process whose lifetime is ending. */
    for (uint32_t i = 0; i < part->thread_index; ++i)
      pok_lockobj_forget_framed_wait(&port->lock, part->thread_index_low + i);

    if (port->framed_grant) {
      pok_threads[port->framed_grant - 1].apex_framed_grant = NULL;
      pok_port_queueing_framed_grant(port);
    }
  }
}
#endif

static pok_framed_ring_t framed_cursor(const pok_port_t *port) {
  return (pok_framed_ring_t){port->off_b, port->off_e, port->full};
}

pok_port_size_t pok_port_queueing_framed_count(const pok_port_t *port) {
  if (port->framed_cleared_grant)
    return 0;
  const pok_framed_ring_t ring = framed_cursor(port);
  return pok_framed_count(&ring, port->size, port->max_message_size);
}

pok_ret_t pok_port_queueing_framed_write(pok_port_t *port, const void *data,
                                         pok_port_size_t length) {
  pok_framed_ring_t ring = framed_cursor(port);
  const pok_ret_t ret =
      pok_framed_push(&ring, (uint8_t *)&pok_queue.data[port->index],
                      port->size, port->max_message_size, data, length);
  if (ret == POK_ERRNO_OK) {
    port->off_e = ring.tail;
    port->empty = FALSE;
    port->full = ring.full;
  }
  return ret;
}

pok_ret_t pok_port_queueing_framed_peek(const pok_port_t *port, void *data,
                                        pok_port_size_t capacity,
                                        pok_port_size_t *length) {
  const pok_framed_ring_t ring = framed_cursor(port);
  return pok_framed_peek(&ring, (const uint8_t *)&pok_queue.data[port->index],
                         port->max_message_size, data, capacity, length);
}

void pok_port_queueing_framed_pop(pok_port_t *port) {
  pok_framed_ring_t ring = framed_cursor(port);
  pok_framed_pop(&ring, port->size, port->max_message_size);
  port->off_b = ring.head;
  port->full = ring.full;
  port->empty = pok_framed_empty(&ring);
}
#endif

/*
 * This function is designed to transfer data from one port to another
 * It is called when we transfer all data from one partition to the
 * others.
 */
pok_ret_t pok_port_transfer(const uint8_t pid_dst, const uint8_t pid_src) {
  pok_port_size_t len = 0;
  pok_port_size_t src_len_consumed = 0;

  if (pok_ports[pid_src].empty == TRUE) {
    return POK_ERRNO_EMPTY;
  }

  if (pok_ports[pid_src].kind == POK_PORT_KIND_QUEUEING) {
    len = pok_port_available_size(pid_dst);
  } else {
    if (pok_ports[pid_src].size != pok_ports[pid_dst].size) {
      return POK_ERRNO_SIZE;
    }

    len = pok_ports[pid_src].size;
  }

  if (pok_ports[pid_src].kind == POK_PORT_KIND_QUEUEING) {
    src_len_consumed = pok_port_consumed_size(pid_src);

    if (src_len_consumed == 0) {
      return POK_ERRNO_SIZE;
    }

    if (len > src_len_consumed) {
      len = src_len_consumed;
    }
    /*
     * Here, we check the size of data produced in the source port.
     * If there is more free space in the destination port, the size
     * of copied data will be the occupied size in the source port.
     */
  }

  if (len == 0) {
    return POK_ERRNO_SIZE;
  }
  /*
   * Len is the size to copy. If size is null, it's better to return
   * directly
   */

  memcpy(&pok_queue.data[pok_ports[pid_dst].index + pok_ports[pid_dst].off_e],
         &pok_queue.data[pok_ports[pid_src].index + pok_ports[pid_src].off_b],
         len);

  if (pok_ports[pid_src].kind == POK_PORT_KIND_QUEUEING) {
    pok_ports[pid_dst].off_e =
        (pok_ports[pid_dst].off_e + len) % pok_ports[pid_dst].size;
    pok_ports[pid_src].off_b =
        (pok_ports[pid_src].off_b + len) % pok_ports[pid_src].size;

    if (pok_ports[pid_src].off_b == pok_ports[pid_src].off_e) {
      pok_ports[pid_src].empty = TRUE;
      pok_ports[pid_src].full = FALSE;
    }
  } else {
    pok_ports[pid_src].empty = TRUE;
  }

  pok_ports[pid_src].full = FALSE;
  pok_ports[pid_dst].empty = FALSE;

  return POK_ERRNO_OK;
}

#endif

#if defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_PORTS_QUEUEING) ||  \
    defined(POK_NEEDS_PORTS_VIRTUAL)
bool_t pok_own_port(const uint8_t partition, const uint8_t port) {
  if (port > POK_CONFIG_NB_PORTS) {
    return FALSE;
  }

#ifdef POK_CONFIG_PARTITIONS_PORTS
  if ((((uint8_t[])POK_CONFIG_PARTITIONS_PORTS)[port]) == partition) {
    return TRUE;
  }
#endif

  return FALSE;
}

#endif
