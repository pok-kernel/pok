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

#ifndef POK_APEX_TIME_CONVERSION_H
#define POK_APEX_TIME_CONVERSION_H

#include <types.h>

/* Convert a nonnegative APEX duration. Each caller handles its own sentinel
 * and syscall-width limits before or after conversion as appropriate. */
static inline uint64_t apex_ns_to_us_ceil(uint64_t ns) {
  return ns / 1000 + (ns % 1000 != 0);
}

/* These APEX backends encode an infinite wait as all bits set. */
static inline uint64_t apex_timeout_ns(int64_t timeout) {
  return timeout < 0 ? ~(uint64_t)0 : (uint64_t)timeout;
}

#endif
