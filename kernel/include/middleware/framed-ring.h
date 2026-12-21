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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_MIDDLEWARE_FRAMED_RING_H
#define POK_MIDDLEWARE_FRAMED_RING_H

#include <errno.h>
#include <libc.h>
#include <types.h>

/* Byte offsets into equally sized slots. The caller owns storage and locking.
 */
typedef struct {
  pok_port_size_t head, tail;
  bool_t full;
} pok_framed_ring_t;

#define POK_FRAME_SLOT_SIZE(capacity) (sizeof(pok_port_size_t) + (capacity))

static inline bool_t pok_framed_empty(const pok_framed_ring_t *ring) {
  return ring->head == ring->tail && !ring->full;
}

static inline pok_port_size_t pok_framed_count(const pok_framed_ring_t *ring,
                                               pok_port_size_t size,
                                               pok_port_size_t capacity) {
  if (ring->full)
    return size / POK_FRAME_SLOT_SIZE(capacity);
  const pok_port_size_t bytes = ring->tail >= ring->head
                                    ? ring->tail - ring->head
                                    : size - ring->head + ring->tail;
  return bytes / POK_FRAME_SLOT_SIZE(capacity);
}

static inline pok_ret_t pok_framed_push(pok_framed_ring_t *ring,
                                        uint8_t *storage, pok_port_size_t size,
                                        pok_port_size_t capacity,
                                        const void *data,
                                        pok_port_size_t length) {
  if (!length || length > capacity)
    return POK_ERRNO_SIZE;
  if (ring->full)
    return POK_ERRNO_FULL;
  uint8_t *slot = storage + ring->tail;
  memcpy(slot, &length, sizeof(length));
  memcpy(slot + sizeof(length), data, length);
  ring->tail = (ring->tail + POK_FRAME_SLOT_SIZE(capacity)) % size;
  ring->full = ring->tail == ring->head;
  return POK_ERRNO_OK;
}

static inline pok_ret_t pok_framed_peek(const pok_framed_ring_t *ring,
                                        const uint8_t *storage,
                                        pok_port_size_t capacity, void *data,
                                        pok_port_size_t output_capacity,
                                        pok_port_size_t *length) {
  if (pok_framed_empty(ring))
    return POK_ERRNO_EMPTY;
  const uint8_t *slot = storage + ring->head;
  pok_port_size_t size;
  memcpy(&size, slot, sizeof(size));
  if (!size || size > capacity || size > output_capacity)
    return POK_ERRNO_SIZE;
  memcpy(data, slot + sizeof(size), size);
  *length = size;
  return POK_ERRNO_OK;
}

/* Requires a frame at the head, normally checked by peek. */
static inline void pok_framed_pop(pok_framed_ring_t *ring, pok_port_size_t size,
                                  pok_port_size_t capacity) {
  ring->head = (ring->head + POK_FRAME_SLOT_SIZE(capacity)) % size;
  ring->full = FALSE;
}

#endif
