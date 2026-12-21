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

#ifdef POK_NEEDS_MIDDLEWARE
#ifdef POK_NEEDS_BUFFERS

#include <core/syscall.h>
#include <errno.h>
#include <libc/string.h>
#include <middleware/buffer.h>
#include <types.h>

extern pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];

#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_ARINC653_BUFFER)
static uint32_t buffer_occupancy(const pok_buffer_t *buffer) {
  const pok_port_size_t used =
      buffer->ring.full ? buffer->size
      : buffer->ring.off_e >= buffer->ring.off_b
          ? buffer->ring.off_e - buffer->ring.off_b
          : buffer->size - buffer->ring.off_b + buffer->ring.off_e;
  return used / buffer->msgsize;
}
#endif

pok_ret_t pok_buffer_status(const pok_buffer_id_t id,
                            pok_buffer_status_t *status) {
  if (id >= POK_CONFIG_NB_BUFFERS || !pok_buffers[id].ready)
    return POK_ERRNO_EINVAL;

#ifdef POK_NEEDS_BUFFER_SINGLE_THREAD_POLL
  status->nb_messages = buffer_occupancy(&pok_buffers[id]);
#else
  /* FIXME : should fix this later */
  status->nb_messages = 0;
#endif
  status->max_messages = pok_buffers[id].size / pok_buffers[id].msgsize;
  status->message_size = pok_buffers[id].msgsize;
  status->waiting_processes = 0;

  return POK_ERRNO_OK;
}

#ifdef POK_NEEDS_ARINC653_BUFFER
#ifndef POK_NEEDS_BUFFER_SINGLE_THREAD_POLL
static pok_ret_t buffer_waiters(uint32_t id, pok_lockobj_kind_t kind,
                                uint32_t *count) {
  pok_lockobj_lockattr_t attr = {
      .operation = LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT,
      .obj_kind = kind,
  };
  const pok_ret_t rc =
      pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, id, (uint32_t)&attr);
  if (rc == POK_ERRNO_OK)
    *count += attr.timeout;
  return rc;
}
#endif

pok_ret_t pok_buffer_apex_status(pok_buffer_id_t id,
                                 pok_buffer_status_t *status) {
  const pok_ret_t rc = pok_buffer_status(id, status);
  if (rc != POK_ERRNO_OK)
    return rc;
  const pok_buffer_t *buffer = &pok_buffers[id];
  status->nb_messages = buffer->apex_slots ? buffer->ring.message_count
                                           : buffer_occupancy(buffer);
#if defined(POK_NEEDS_BUFFER_BLOCKING)
  const pok_sem_id_t ids[] = {buffer->items, buffer->slots, buffer->copy_lock};
  for (unsigned i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
    const pok_ret_t result = buffer_waiters(ids[i], POK_LOCKOBJ_KIND_SEMAPHORE,
                                            &status->waiting_processes);
    if (result != POK_ERRNO_OK)
      return result;
  }
#elif !defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL)
  return buffer_waiters(buffer->lock, POK_LOCKOBJ_KIND_EVENT,
                        &status->waiting_processes);
#endif
  return POK_ERRNO_OK;
}
#endif

#endif /* POK_NEEDS_BUFFERS */
#endif
