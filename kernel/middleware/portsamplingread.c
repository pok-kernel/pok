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

#ifdef POK_NEEDS_PORTS_SAMPLING
#include <core/lockobj.h>
#include <core/partition.h>
#include <core/sched.h>
#include <core/time.h>
#include <errno.h>
#include <libc.h>
#include <middleware/port.h>
#include <middleware/queue.h>
#include <middleware/sampling.h>
#include <types.h>

extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];
extern pok_queue_t pok_queue;

pok_ret_t pok_port_sampling_read(const pok_port_id_t id, void *data,
                                 pok_port_size_t *len, bool_t *valid) {
  pok_ret_t ret;

  if (data == NULL) {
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

  if (pok_ports[id].kind != POK_PORT_KIND_SAMPLING) {
    return POK_ERRNO_EINVAL;
  }

  if (pok_ports[id].direction != POK_PORT_DIRECTION_IN) {
    return POK_ERRNO_MODE;
  }

  const uint8_t pid = pok_current_partition;
  void *ptr = data - pok_partitions[pid].base_addr;
  if (!pok_check_ptr_in_partition(pid, ptr, pok_ports[id].size))
    return POK_ERRNO_EINVAL;

  ret = pok_lockobj_lock(&pok_ports[id].lock, NULL);
  if (ret != POK_ERRNO_OK)
    return ret;
  pok_port_t *port = &pok_ports[id];
  ret = pok_sample_read(
      &port->sample, !port->empty, &pok_queue.data[port->index + port->off_b],
      data, port->refresh, POK_GETTICK(), len, &port->last_sample_read_valid);
  *valid = port->last_sample_read_valid;
  pok_lockobj_unlock(&port->lock, NULL);
  return ret;
}

#endif
