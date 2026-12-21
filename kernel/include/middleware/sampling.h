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

/* APEX endpoint admission. Adapters resolve direction and configured size
 * before passing transport-independent values here. */
static inline bool_t pok_apex_sample_config_valid(pok_port_size_t size,
                                                  pok_port_size_t limit,
                                                  uint64_t refresh) {
  return size != 0 && size <= limit && refresh != 0 &&
         refresh <= 0x7fffffffffffffffull;
}

static inline pok_ret_t pok_apex_sample_write_check(bool_t source,
                                                    pok_port_size_t capacity,
                                                    pok_port_size_t length) {
  if (!length)
    return POK_ERRNO_EINVAL;
  if (!source)
    return POK_ERRNO_DIRECTION;
  return length > capacity ? POK_ERRNO_SIZE : POK_ERRNO_OK;
}

/* Called after endpoint and output validation, with stable sample storage. */
static inline pok_ret_t pok_sample_read(const pok_sample_t *sample,
                                        bool_t present, const void *storage,
                                        void *data, uint64_t refresh,
                                        uint64_t now, pok_port_size_t *length,
                                        bool_t *last_read_valid) {
  const pok_ret_t result =
      pok_sample_copy(sample, present, storage, data, sample->length);
  *length = present ? sample->length : 0;
  *last_read_valid =
      pok_sample_is_fresh(present, sample->timestamp, refresh, now);
  return result;
}

#endif
