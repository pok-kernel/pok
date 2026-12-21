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

#ifndef POK_CORE_APEX_BLOCKING_H
#define POK_CORE_APEX_BLOCKING_H

#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <errno.h>

/* Call only on a path that would put the caller to sleep. Internal port
 * locks are not process-owned ceiling mutexes. */
static inline bool_t pok_apex_can_block(void) {
  /* Initialization implicitly owns the partition's preemption lock. */
  if (POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_NORMAL)
    return FALSE;
  if (POK_CURRENT_PARTITION.thread_error &&
      POK_SCHED_CURRENT_THREAD == POK_CURRENT_PARTITION.thread_error)
    return FALSE;
#ifdef POK_NEEDS_LOCKOBJECTS
  if (POK_CURRENT_THREAD.ceiling_top)
    return FALSE;
#endif
  return TRUE;
}

/* After an immediate framed transfer has failed, decide whether to enqueue. */
static inline pok_ret_t
pok_apex_framed_wait_check(uint64_t timeout, uint64_t deadline, uint64_t now) {
  if (!timeout)
    return POK_ERRNO_UNAVAILABLE;
  if (!pok_apex_can_block())
    return POK_ERRNO_MODE;
  if (timeout != ~(uint64_t)0 && now >= deadline)
    return POK_ERRNO_TIMEOUT;
  return POK_ERRNO_OK;
}

/* Larger age means earlier arrival. Equal ranks keep the first candidate. */
static inline bool_t pok_apex_framed_waiter_precedes(bool_t by_priority,
                                                     uint8_t priority,
                                                     uint64_t age,
                                                     uint8_t selected_priority,
                                                     uint64_t selected_age) {
  if (by_priority && priority != selected_priority)
    return priority > selected_priority;
  return age > selected_age;
}

#endif
