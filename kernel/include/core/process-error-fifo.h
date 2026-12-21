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

#ifndef POK_PROCESS_ERROR_FIFO_H
#define POK_PROCESS_ERROR_FIFO_H

#include <core/error.h>

#define POK_PROCESS_ERROR_FIFO_CAPACITY 4u

/* Callers must serialize access to a partition's FIFO. A full push
 * leaves the existing reports unchanged so the caller can escalate. */
typedef struct {
  pok_error_status_t slots[POK_PROCESS_ERROR_FIFO_CAPACITY];
  uint8_t head;
  uint8_t count;
} pok_process_error_fifo_t;

static inline void
pok_process_error_fifo_reset(pok_process_error_fifo_t *fifo) {
  fifo->head = 0;
  fifo->count = 0;
}

static inline bool_t
pok_process_error_fifo_push(pok_process_error_fifo_t *fifo,
                            const pok_error_status_t *report) {
  if (fifo->count == POK_PROCESS_ERROR_FIFO_CAPACITY)
    return FALSE;
  const uint32_t tail =
      (fifo->head + fifo->count) % POK_PROCESS_ERROR_FIFO_CAPACITY;
  fifo->slots[tail] = *report;
  ++fifo->count;
  return TRUE;
}

static inline const pok_error_status_t *
pok_process_error_fifo_front(const pok_process_error_fifo_t *fifo) {
  return fifo->count ? &fifo->slots[fifo->head] : NULL;
}

static inline bool_t
pok_process_error_fifo_pop(pok_process_error_fifo_t *fifo) {
  if (fifo->count == 0)
    return FALSE;
  fifo->head = (fifo->head + 1u) % POK_PROCESS_ERROR_FIFO_CAPACITY;
  --fifo->count;
  return TRUE;
}

#endif
