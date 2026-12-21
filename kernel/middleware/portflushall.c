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
 * \file    middleware/portflushall.c
 * \brief   Flush the ports and send the data of IN ports to OUT ports
 * \date    2008-2009
 * \author  Julien Delange
 * \author  Laurent Lec
 */

#if defined(POK_NEEDS_PORTS_QUEUEING) || defined(POK_NEEDS_PORTS_SAMPLING)

#include <libc.h>
#include <types.h>

#include <core/lockobj.h>
#include <core/partition.h>

#include <middleware/port.h>
#include <middleware/queue.h>

extern uint8_t
    pok_ports_nb_destinations[POK_CONFIG_NB_PORTS]; /**  from deployment.c when
                                                       using code generation */
extern uint8_t pok_ports_nb_ports_by_partition
    [POK_CONFIG_NB_PARTITIONS]; /**  from deployment.c when using code
                                   generation */
extern uint8_t
    *pok_ports_destinations[POK_CONFIG_NB_PORTS]; /**  from deployment.c when
                                                     using code generation */
extern uint8_t
    *pok_ports_by_partition[POK_CONFIG_NB_PARTITIONS]; /**  from deployment.c
                                                          when using code
                                                          generation */
extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS]; /**  from deployment.c when
                                                     using code generation */
extern uint8_t
    pok_ports_nodes[POK_CONFIG_NB_GLOBAL_PORTS]; /**  from deployment.c when
                                                    using code generation */
extern uint8_t pok_global_ports_to_local_ports
    [POK_CONFIG_NB_GLOBAL_PORTS]; /**  from deployment.c when using code
                                     generation */
extern pok_queue_t pok_queue;

uint8_t pok_buffer_flush[POK_PORT_MAX_SIZE];

#ifdef POK_NEEDS_PORTS_QUEUEING
static pok_port_t *framed_destination(uint8_t source, uint8_t index) {
  const uint8_t gid = pok_ports_destinations[source][index];
  if (gid >= POK_CONFIG_NB_GLOBAL_PORTS)
    return NULL;
  const uint8_t local = pok_global_ports_to_local_ports[gid];
  if (local >= POK_CONFIG_NB_PORTS)
    return NULL;
  return &pok_ports[local];
}

/* Framed queues are single-core: the scheduler serializes this transfer with
 * partition execution. Never block in the scheduler on a port lock. */
static void flush_framed(uint8_t source) {
  pok_port_t *port = &pok_ports[source];
  const uint8_t targets = pok_ports_nb_destinations[source];
  if (!targets)
    return;

  bool_t transferred = FALSE;
  while (!port->empty) {
    pok_port_size_t length;
    if (pok_port_queueing_framed_peek(port, pok_buffer_flush,
                                      sizeof(pok_buffer_flush),
                                      &length) != POK_ERRNO_OK)
      break;

    /* All destinations must be ready before committing this message. */
    bool_t ready = TRUE;
    for (uint8_t i = 0; i < targets; ++i) {
      const pok_port_t *dest = framed_destination(source, i);
      if (!dest || !dest->ready || dest->kind != POK_PORT_KIND_QUEUEING ||
          dest->direction != POK_PORT_DIRECTION_IN || dest->full ||
          dest->framed_cleared_grant || dest->max_message_size < length) {
        ready = FALSE;
        break;
      }
    }
    if (!ready)
      break;

    for (uint8_t i = 0; i < targets; ++i)
      pok_port_queueing_framed_write(framed_destination(source, i),
                                     pok_buffer_flush, length);
    pok_port_queueing_framed_pop(port);
    transferred = TRUE;
  }
  port->must_be_flushed = !port->empty;
  if (transferred) {
#if POK_CONFIG_NB_PROCESSORS == 1
    for (uint8_t i = 0; i < targets; ++i)
      pok_port_queueing_framed_grant(framed_destination(source, i));
    pok_port_queueing_framed_grant(port);
#endif
  }
}
#endif

void pok_port_flush_partition(uint8_t pid) {
  uint8_t nb;
  uint8_t local;
  uint8_t i;
  uint8_t j;
  uint8_t ndest;
  uint8_t local_dest;  /* recipient port, global id */
  uint8_t global_dest; /* recipient port, local id  */
  pok_port_size_t len;

  nb = pok_ports_nb_ports_by_partition[pid];

  for (i = 0; i < nb; i++) {
    local = pok_ports_by_partition[pid][i];

    if (pok_ports[local].direction != POK_PORT_DIRECTION_OUT) {
      continue;
    }

    if (pok_ports[local].empty == TRUE) {
      continue;
    }

    if (pok_ports[local].must_be_flushed == FALSE) {
      continue;
    }

#ifdef POK_NEEDS_PORTS_QUEUEING
    if (pok_ports[local].max_message_size != 0) {
      flush_framed(local);
      continue;
    }
#endif

    len = pok_port_consumed_size(local);

    if (pok_port_get(local, pok_buffer_flush, len) != POK_ERRNO_OK) {
      continue;
    }

    ndest = pok_ports_nb_destinations[local];

    for (j = 0; j < ndest; j++) {
      global_dest = pok_ports_destinations[local][j];

      local_dest = pok_global_ports_to_local_ports[global_dest];
      if (pok_ports[local_dest].ready != TRUE) {
        continue;
      }

      if (pok_ports[local_dest].direction != POK_PORT_DIRECTION_IN) {
        continue;
      }

#ifdef POK_NEEDS_PORTS_QUEUEING
      if (pok_ports[local_dest].max_message_size != 0)
        continue;
#endif
      pok_port_write(local_dest, pok_buffer_flush, len);

      pok_lockobj_eventbroadcast(&pok_ports[local_dest].lock);
      /*
       * We notify every waiting thread in this port that data are
       * now avaiable
       */
    }
    pok_lockobj_eventbroadcast(&pok_ports[local].lock);
    /*
     * We notify every thread blocked on this port that free space
     * is now available
     */

    pok_ports[local].must_be_flushed = FALSE;
  }
}

/**
 * Flush all the ports, write all OUT ports to their destinations.
 * This function is called at each major frame
 */
void pok_port_flushall(void) {
  uint8_t p;
  for (p = 0; p < POK_CONFIG_NB_PARTITIONS; p++) {
    if ((pok_partitions[p].mode == POK_PARTITION_MODE_NORMAL) ||
        (pok_partitions[p].mode == POK_PARTITION_MODE_IDLE)) {
      pok_port_flush_partition(p);
    }
  }
}

#endif
