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
  const pok_port_size_t length = pok_ports[id].sample.length;
  ret = pok_port_get(id, data, length);

  if (ret == POK_ERRNO_EMPTY) {
    pok_ports[id].last_sample_read_valid = FALSE;
    pok_lockobj_unlock(&pok_ports[id].lock, NULL);
    *len = 0;
    *valid = 0;
    return POK_ERRNO_EMPTY;
  }

  *valid = pok_sample_is_fresh(TRUE, pok_ports[id].sample.timestamp,
                               pok_ports[id].refresh, POK_GETTICK());

  pok_ports[id].last_sample_read_valid = *valid;
  *len = length;

  pok_lockobj_unlock(&pok_ports[id].lock, NULL);

  return POK_ERRNO_OK;
}

#endif
