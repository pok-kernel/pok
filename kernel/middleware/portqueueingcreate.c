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

#include <core/lockobj.h>
#include <core/partition.h>
#include <core/sched.h>
#include <errno.h>
#include <middleware/framed-ring.h>
#include <middleware/port.h>
#include <middleware/queue.h>
#include <types.h>

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];

static pok_ret_t create_queue(char *name, pok_port_size_t size,
                              pok_port_direction_t direction,
                              pok_port_queueing_discipline_t discipline,
                              pok_port_size_t max_message_size,
                              pok_port_size_t max_messages, pok_port_id_t *id) {
  pok_ret_t ret;
  pok_lockobj_attr_t lockattr;
  if (discipline != POK_QUEUEING_DISCIPLINE_FIFO &&
      (!max_message_size || discipline != POK_QUEUEING_DISCIPLINE_PRIORITY)) {
    return POK_ERRNO_DISCIPLINE;
  }

  ret = pok_port_create(name, size, direction, POK_PORT_KIND_QUEUEING, id);

  /*
   * FIXME: should be done using another way by reinitializing
   * ports when a partition is restarted. At this time, when
   * a partition is restarted, the ports are not reinitialized
   * so that when the partition restart, it tries to reopen
   * ports already created. We pass over actually and keep
   * the port in the previous step, but we should reinitialize
   * the port while reinitializing the partition AND also
   * does not report an OK return code (see below) when trying to re
   * create a port that was already created.
   */
  if (ret == POK_ERRNO_EXISTS) {
    const pok_port_t *port = &pok_ports[*id];
    if (port->max_message_size != max_message_size ||
        port->max_messages != max_messages)
      return POK_ERRNO_EINVAL;
    return max_message_size ? POK_ERRNO_EXISTS : POK_ERRNO_OK;
  }

  if (ret != POK_ERRNO_OK) {
    return ret;
  }

  pok_ports[*id].discipline = discipline;
  pok_ports[*id].max_message_size = max_message_size;
  pok_ports[*id].max_messages = max_messages;

  lockattr.kind = POK_LOCKOBJ_KIND_EVENT;
  lockattr.locking_policy = POK_LOCKOBJ_POLICY_STANDARD;
  ret = pok_lockobj_create(&pok_ports[*id].lock, &lockattr);

  return (ret);
}

pok_ret_t pok_port_queueing_create(char *name, pok_port_size_t size,
                                   pok_port_direction_t direction,
                                   pok_port_queueing_discipline_t discipline,
                                   pok_port_id_t *id) {
  return create_queue(name, size, direction, discipline, 0, 0, id);
}

pok_ret_t pok_port_queueing_create_framed(
    char *name, pok_port_size_t max_message_size, pok_port_size_t max_messages,
    pok_port_direction_t direction, pok_port_queueing_discipline_t discipline,
    pok_port_id_t *id) {
  if (POK_CURRENT_PARTITION.mode == POK_PARTITION_MODE_NORMAL)
    return POK_ERRNO_MODE;

  /* The scheduler's port flush is serialized only on a single processor. */
  if (POK_CONFIG_NB_PROCESSORS != 1)
    return POK_ERRNO_UNAVAILABLE;
  if (max_message_size == 0 ||
      max_message_size > POK_PORT_MAX_SIZE - sizeof(pok_port_size_t) ||
      max_messages == 0)
    return POK_ERRNO_SIZE;
#ifdef POK_CONFIG_APEX_QUEUEING_PORTS
  static const struct {
    pok_port_size_t size, depth;
    pok_port_direction_t direction;
  } configured[POK_CONFIG_NB_PORTS] = POK_CONFIG_APEX_QUEUEING_PORTS;
  pok_port_id_t port;
  if (pok_port_queueing_id(name, &port) != POK_ERRNO_OK ||
      port >= POK_CONFIG_NB_PORTS ||
      !pok_own_port(POK_SCHED_CURRENT_PARTITION, port) ||
      max_message_size != configured[port].size ||
      max_messages != configured[port].depth ||
      direction != configured[port].direction)
    return POK_ERRNO_EINVAL;
#endif
  const pok_port_size_t slot_size = POK_FRAME_SLOT_SIZE(max_message_size);
  if (max_messages > POK_PORT_MAX_SIZE / slot_size)
    return POK_ERRNO_SIZE;
  return create_queue(name, slot_size * max_messages, direction, discipline,
                      max_message_size, max_messages, id);
}

#endif
