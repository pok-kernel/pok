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

#ifndef POK_CORE_APEX_PERIOD_TIME_H
#define POK_CORE_APEX_PERIOD_TIME_H

#include <types.h>

/* Leave the output unchanged when the finite APEX clock would overflow. */
static inline bool_t pok_apex_time_add(uint64_t now, uint64_t delay,
                                       uint64_t *deadline) {
  const uint64_t limit = 0x7fffffffffffffffULL;
  if (now > limit || delay > limit - now)
    return FALSE;
  *deadline = now + delay;
  return TRUE;
}

/* Framed APEX waits encode an infinite timeout as UINT64_MAX.
 * Polling has no finite deadline to validate. */
static inline bool_t pok_apex_framed_deadline(uint64_t now, uint64_t timeout,
                                              uint64_t *deadline) {
  if (timeout == ~(uint64_t)0 || timeout == 0) {
    *deadline = timeout ? timeout : now;
    return TRUE;
  }
  return pok_apex_time_add(now, timeout, deadline);
}

/* Find the next designated window strictly after now. The schedule repeats
 * from clock zero, the origin used by the partition scheduler. */
static inline bool_t
pok_apex_next_processing_start(uint64_t now, uint64_t major_frame,
                               const uint64_t *slots, const uint8_t *owners,
                               const uint8_t *starts, uint32_t count,
                               uint8_t partition, uint64_t *release) {
  if (!major_frame)
    return FALSE;
  const uint64_t phase = now % major_frame;
  uint64_t offset = 0, shortest = ~(uint64_t)0;
  for (uint32_t slot = 0; slot < count; ++slot) {
    if (!slots[slot] || slots[slot] > major_frame - offset)
      return FALSE;
    if (starts[slot] && owners[slot] == partition) {
      const uint64_t delay =
          offset > phase ? offset - phase : major_frame - phase + offset;
      if (delay < shortest)
        shortest = delay;
    }
    offset += slots[slot];
  }
  return offset == major_frame && shortest != ~(uint64_t)0 &&
         pok_apex_time_add(now, shortest, release);
}

/* APEX finite times must fit a signed 64-bit nanosecond value. Keep the
 * configured release grid when a process skips overdue releases. */
static inline bool_t pok_apex_period_next(uint64_t now, uint64_t next,
                                          int64_t period, int64_t capacity,
                                          uint64_t *release) {
  const uint64_t limit = 0x7fffffffffffffffULL;
  if (now > limit || next > limit || period <= 0 || capacity < -1)
    return FALSE;
  if (next < now) {
    const uint64_t delay = (uint64_t)period - (now - next) % (uint64_t)period;
    if (!pok_apex_time_add(now, delay, &next))
      return FALSE;
  }
  if (capacity >= 0 && (uint64_t)capacity > limit - next)
    return FALSE;
  *release = next;
  return TRUE;
}

#endif
