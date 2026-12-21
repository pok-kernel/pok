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

#ifndef __POK_USER_BUFFER_H__
#define __POK_USER_BUFFER_H__

#ifdef POK_NEEDS_MIDDLEWARE
#ifdef POK_NEEDS_BUFFERS

#define POK_BUFFER_STORAGE_CAPACITY 1024u

#define POK_BUFFER_DISCIPLINE_FIFO 1
#define POK_BUFFER_DISCIPLINE_PRIORITY 2

#include <errno.h>
#include <pok-buffer-ring-state.h>
#include <types.h>

#include <core/lockobj.h>

typedef struct {
  pok_bool_t ready;
#ifdef POK_NEEDS_ARINC653_BUFFER
  pok_bool_t apex_slots;
#endif
  pok_buffer_ring_state_t ring;
  pok_size_t size;
  pok_size_t index;
  pok_port_size_t msgsize;
  pok_range_t waiting_processes;
  pok_queueing_discipline_t discipline;
  pok_event_id_t lock;
#ifdef POK_NEEDS_BUFFER_BLOCKING
  pok_sem_id_t copy_lock;
  pok_sem_id_t items;
  pok_sem_id_t slots;
#endif
} pok_buffer_t;

typedef struct {
  uint32_t nb_messages;
  uint32_t max_messages;
  pok_size_t message_size;
  uint32_t waiting_processes;
} pok_buffer_status_t;

pok_ret_t pok_buffer_create(char *name, const pok_port_size_t size,
                            const pok_port_size_t msg_size,
                            const pok_queueing_discipline_t discipline,
                            pok_buffer_id_t *id);

#ifdef POK_NEEDS_ARINC653_BUFFER
/* A slot's starting byte offset also indexes its actual payload length. */
extern uint16_t pok_buffer_slot_lengths[POK_BUFFER_STORAGE_CAPACITY];

pok_ret_t pok_buffer_create_apex(char *name, pok_port_size_t size,
                                 pok_port_size_t msg_size,
                                 pok_queueing_discipline_t discipline,
                                 pok_buffer_id_t *id);
#endif

pok_ret_t pok_buffer_receive(const pok_buffer_id_t id, const uint64_t timeout,
                             void *data, pok_port_size_t *len);

pok_ret_t pok_buffer_receive_apex(pok_buffer_id_t id, uint64_t timeout,
                                  void *data, pok_port_size_t *len);

pok_ret_t pok_buffer_send(const pok_buffer_id_t id, const void *data,
                          const pok_port_size_t len, const uint64_t timeout);

pok_ret_t pok_buffer_send_apex(pok_buffer_id_t id, const void *data,
                               pok_port_size_t len, uint64_t timeout);

pok_ret_t pok_port_buffer_status(const pok_buffer_id_t id,
                                 const pok_buffer_status_t *status);

pok_ret_t pok_buffer_id(char *name, pok_buffer_id_t *id);
pok_ret_t pok_buffer_apex_id(char *name, pok_buffer_id_t *id);

pok_ret_t pok_buffer_status(pok_buffer_id_t id, pok_buffer_status_t *status);
#ifdef POK_NEEDS_ARINC653_BUFFER
pok_ret_t pok_buffer_apex_status(pok_buffer_id_t id,
                                 pok_buffer_status_t *status);
#endif

#endif
#endif

#endif
