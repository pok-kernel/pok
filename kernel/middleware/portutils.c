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

#include <core/time.h>
#include <libc.h>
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
    return pok_ports[pid].sample_length;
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
    if (pok_ports[pid].empty == TRUE) {
      return POK_ERRNO_EMPTY;
    }

    if (size > pok_ports[pid].size) {
      return POK_ERRNO_SIZE;
    }

    memcpy(data, &pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_b],
           size);

    return POK_ERRNO_OK;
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
  case POK_PORT_KIND_SAMPLING:

    if (size > pok_ports[pid].size) {
      return POK_ERRNO_SIZE;
    }

    memcpy(&pok_queue.data[pok_ports[pid].index + pok_ports[pid].off_e], data,
           size);

    pok_ports[pid].empty = FALSE;
    pok_ports[pid].sample_length = size;
    pok_ports[pid].last_receive = POK_GETTICK();

    return POK_ERRNO_OK;
#endif

  default:
    return POK_ERRNO_EINVAL;
  }
}

#ifdef POK_NEEDS_PORTS_QUEUEING
static pok_port_size_t framed_slot_size(const pok_port_t *port) {
  return sizeof(pok_port_size_t) + port->max_message_size;
}

pok_port_size_t pok_port_queueing_framed_count(const pok_port_t *port) {
  if (port->empty)
    return 0;
  if (port->full)
    return port->max_messages;
  const pok_port_size_t bytes = port->off_e >= port->off_b
                                    ? port->off_e - port->off_b
                                    : port->size - port->off_b + port->off_e;
  return bytes / framed_slot_size(port);
}

pok_ret_t pok_port_queueing_framed_write(pok_port_t *port, const void *data,
                                         pok_port_size_t length) {
  if (length == 0 || length > port->max_message_size)
    return POK_ERRNO_SIZE;
  if (port->full)
    return POK_ERRNO_FULL;

  char *slot = &pok_queue.data[port->index + port->off_e];
  memcpy(slot, &length, sizeof(length));
  memcpy(slot + sizeof(length), data, length);
  port->off_e = (port->off_e + framed_slot_size(port)) % port->size;
  port->empty = FALSE;
  port->full = port->off_e == port->off_b;
  return POK_ERRNO_OK;
}

pok_ret_t pok_port_queueing_framed_peek(const pok_port_t *port, void *data,
                                        pok_port_size_t capacity,
                                        pok_port_size_t *length) {
  if (port->empty)
    return POK_ERRNO_EMPTY;

  const char *slot = &pok_queue.data[port->index + port->off_b];
  pok_port_size_t size;
  memcpy(&size, slot, sizeof(size));
  if (size == 0 || size > port->max_message_size || size > capacity)
    return POK_ERRNO_SIZE;
  memcpy(data, slot + sizeof(size), size);
  *length = size;
  return POK_ERRNO_OK;
}

void pok_port_queueing_framed_pop(pok_port_t *port) {
  port->off_b = (port->off_b + framed_slot_size(port)) % port->size;
  port->full = FALSE;
  port->empty = port->off_b == port->off_e;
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
