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

#ifndef POK_APEX_SAMPLING_ABI_H
#define POK_APEX_SAMPLING_ABI_H

#include <types.h>

/* Return codes on this interface are APEX return codes, not kernel errno. */
enum apex_sampling_result {
  APEX_SAMPLE_OK = 0,
  APEX_SAMPLE_NO_ACTION = 1,
  APEX_SAMPLE_INVALID_PARAM = 3,
  APEX_SAMPLE_INVALID_CONFIG = 4,
  APEX_SAMPLE_INVALID_MODE = 5,
};
enum apex_sampling_direction {
  APEX_SAMPLE_SOURCE = 0,
  APEX_SAMPLE_DESTINATION = 1,
};
enum apex_sampling_op {
  SAMPLING_CREATE,
  SAMPLING_WRITE,
  SAMPLING_READ,
  SAMPLING_ID,
  SAMPLING_STATUS
};
struct apex_sampling_request {
  uint32_t id, address, length, validity, direction, reserved;
  uint64_t refresh;
};
struct apex_sampling_status {
  uint64_t refresh;
  uint32_t size, direction, valid, reserved;
};

/* Shape only: the port still validates that each guest range is writable. */
static inline int
apex_sampling_read_layout_valid(const struct apex_sampling_request *req,
                                uint32_t capacity) {
  const uint32_t length = req->length, validity = req->validity;
  const uint64_t payload_end = (uint64_t)req->address + capacity;
  const uint32_t output_size = sizeof(uint32_t);
  if ((length | validity) % output_size || length == validity)
    return 0;
  return !(length < payload_end &&
           req->address < (uint64_t)length + output_size) &&
         !(validity < payload_end &&
           req->address < (uint64_t)validity + output_size);
}

_Static_assert(__builtin_offsetof(struct apex_sampling_request, refresh) == 24,
               "APEX sampling request refresh offset");
_Static_assert(sizeof(struct apex_sampling_request) == 32,
               "APEX sampling request size");
_Static_assert(sizeof(struct apex_sampling_status) == 24,
               "APEX sampling status size");

#endif
