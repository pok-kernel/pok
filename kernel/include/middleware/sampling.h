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

#ifndef POK_MIDDLEWARE_SAMPLING_H
#define POK_MIDDLEWARE_SAMPLING_H

#include <errno.h>
#include <libc.h>
#include <types.h>

/* Payload storage and the choice of when to publish belong to the caller. */
typedef struct {
  uint64_t timestamp;
  pok_port_size_t length;
} pok_sample_t;

static inline pok_ret_t pok_sample_publish(pok_sample_t *sample, void *storage,
                                           pok_port_size_t capacity,
                                           const void *data,
                                           pok_port_size_t length,
                                           uint64_t now) {
  if (length > capacity)
    return POK_ERRNO_SIZE;
  memcpy(storage, data, length);
  *sample = (pok_sample_t){.timestamp = now, .length = length};
  return POK_ERRNO_OK;
}

static inline pok_ret_t pok_sample_copy(const pok_sample_t *sample,
                                        bool_t present, const void *storage,
                                        void *data, pok_port_size_t length) {
  if (!present)
    return POK_ERRNO_EMPTY;
  if (length > sample->length)
    return POK_ERRNO_SIZE;
  memcpy(data, storage, length);
  return POK_ERRNO_OK;
}

/* The sample is still valid at the exact end of its refresh period. */
static inline bool_t pok_sample_is_fresh(bool_t present, uint64_t timestamp,
                                         uint64_t refresh, uint64_t now) {
  return present && now - timestamp <= refresh;
}

#endif
