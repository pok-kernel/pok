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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <core/time.h>
#include <middleware/port.h>

pok_partition_t pok_partitions[POK_CONFIG_NB_PARTITIONS];
pok_thread_t pok_threads[POK_CONFIG_NB_THREADS];
pok_port_t pok_ports[POK_CONFIG_NB_PORTS];
volatile uint64_t pok_tick_counter;
int spinlocks[POK_CONFIG_NB_PROCESSORS];

static uint32_t last_woken = POK_CONFIG_NB_THREADS;

uint8_t pok_get_proc_id(void) { return 0; }

void pok_sched_unlock_thread(uint32_t id) { last_woken = id; }

static bool_t queue_waiter(pok_port_t *port, uint32_t id) {
  pok_threads[id].apex_event_wait = &port->lock;
  return pok_lockobj_enqueue(&port->lock.event_fifo, id,
                             POK_QUEUEING_DISCIPLINE_FIFO) == POK_ERRNO_OK;
}

int main(void) {
  pok_port_t *cleared = &pok_ports[0];
  pok_port_t *ordinary = &pok_ports[1];
  pok_port_t *peer = &pok_ports[2];

  pok_partitions[0].thread_index_low = 1;
  pok_partitions[0].thread_index = 3;

  for (uint32_t i = 0; i < POK_CONFIG_NB_PORTS; ++i) {
    pok_ports[i].kind = POK_PORT_KIND_QUEUEING;
    pok_ports[i].direction = POK_PORT_DIRECTION_IN;
    pok_ports[i].max_message_size = 4;
    pok_ports[i].off_e = 8;
    pok_lockobj_fifo_init(&pok_ports[i].lock.event_fifo);
  }
  cleared->framed_cleared_grant = TRUE;
  cleared->framed_grant = 2;
  pok_threads[1].apex_framed_grant = &cleared->lock;

  ordinary->framed_grant = 4;
  pok_threads[3].apex_framed_grant = &ordinary->lock;

  peer->partition = 1;
  peer->framed_grant = 5;
  pok_threads[4].apex_framed_grant = &peer->lock;
  if (!queue_waiter(cleared, 2) || !queue_waiter(peer, 5))
    return 1;

  pok_port_queueing_framed_restart(0);

  if (cleared->framed_grant || cleared->framed_cleared_grant ||
      !cleared->empty || cleared->off_b || cleared->off_e ||
      pok_threads[1].apex_framed_grant || pok_threads[2].apex_event_wait ||
      !pok_lockobj_fifo_is_empty(&cleared->lock.event_fifo))
    return 2;
  if (ordinary->framed_grant || ordinary->empty || ordinary->off_e != 8 ||
      pok_threads[3].apex_framed_grant)
    return 3;
  if (peer->framed_grant != 5 ||
      pok_threads[4].apex_framed_grant != &peer->lock ||
      pok_threads[5].apex_event_wait != &peer->lock ||
      pok_lockobj_get_head(&peer->lock.event_fifo) != 5 ||
      last_woken != POK_CONFIG_NB_THREADS)
    return 4;

  /* A fresh process with a reused ID can acquire a new grant. */
  if (!queue_waiter(cleared, 2))
    return 5;
  cleared->empty = FALSE;
  cleared->off_e = 8;
  pok_port_queueing_framed_grant(cleared);
  if (cleared->framed_grant != 3 || last_woken != 2 ||
      !pok_lockobj_fifo_is_empty(&cleared->lock.event_fifo))
    return 6;
  return 0;
}
