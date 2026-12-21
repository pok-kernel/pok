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

#include <core/sched.h>
#include <errno.h>
#include <middleware/port.h>
#include <types.h>

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];

#ifndef POK_GENERATED_CODE
pok_ret_t pok_port_queueing_status(const pok_port_id_t id,
                                   pok_port_queueing_status_t *status) {
  if (id > POK_CONFIG_NB_PORTS) {
    return POK_ERRNO_EINVAL;
  }

  if (!pok_own_port(POK_SCHED_CURRENT_PARTITION, id)) {
    return POK_ERRNO_PORT;
  }

  if (pok_ports[id].ready == FALSE) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_ports[id].kind != POK_PORT_KIND_QUEUEING) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_ports[id].partition != POK_SCHED_CURRENT_PARTITION) {
    return POK_ERRNO_EINVAL;
  }

  status->size = pok_ports[id].size;
  status->direction = pok_ports[id].direction;
  status->waiting_processes = 0;

  return POK_ERRNO_OK;
}

#endif /* POK_GENERATED_CODE */

pok_port_size_t pok_port_queueing_framed_capacity(pok_port_id_t id) {
  if (id >= POK_CONFIG_NB_PORTS ||
      !pok_own_port(POK_SCHED_CURRENT_PARTITION, id))
    return 0;
  const pok_port_t *port = &pok_ports[id];
  if (!port->ready || port->kind != POK_PORT_KIND_QUEUEING)
    return 0;
  return port->max_message_size;
}

pok_ret_t
pok_port_queueing_framed_status(pok_port_id_t id,
                                pok_queueing_framed_status_t *status) {
  if (id >= POK_CONFIG_NB_PORTS ||
      !pok_own_port(POK_SCHED_CURRENT_PARTITION, id))
    return POK_ERRNO_PORT;

  pok_port_t *port = &pok_ports[id];
  if (!port->ready || port->kind != POK_PORT_KIND_QUEUEING ||
      !port->max_message_size)
    return POK_ERRNO_PORT;

  pok_ret_t ret = pok_lockobj_lock(&port->lock, NULL);
  if (ret != POK_ERRNO_OK)
    return ret;
  *status = (pok_queueing_framed_status_t){
      .max_message_size = port->max_message_size,
      .max_messages = port->max_messages,
      .direction = port->direction,
      .messages = pok_port_queueing_framed_count(port),
      .waiters = pok_lockobj_event_waiter_count(&port->lock),
  };
  return pok_lockobj_unlock(&port->lock, NULL);
}

pok_ret_t pok_port_queueing_framed_clear(pok_port_id_t id) {
  if (!pok_port_queueing_framed_capacity(id))
    return POK_ERRNO_PORT;

  pok_port_t *port = &pok_ports[id];
  if (port->direction != POK_PORT_DIRECTION_IN)
    return POK_ERRNO_DIRECTION;

  const pok_ret_t ret = pok_lockobj_lock(&port->lock, NULL);
  if (ret != POK_ERRNO_OK)
    return ret;
#if POK_CONFIG_NB_PROCESSORS == 1
  if (port->framed_grant) {
    /* Keep an already granted frame, but discard all unassigned frames.
     * The grant owner can still consume the head on syscall continuation. */
    port->off_e =
        (port->off_b + sizeof(pok_port_size_t) + port->max_message_size) %
        port->size;
    port->full = port->off_e == port->off_b;
    port->framed_cleared_grant = TRUE;
    return pok_lockobj_unlock(&port->lock, NULL);
  }
#endif
  port->off_b = port->off_e = 0;
  port->full = FALSE;
  port->empty = TRUE;
  /* Clearing a receive queue must not signal processes waiting on it. */
  return pok_lockobj_unlock(&port->lock, NULL);
}

#endif
