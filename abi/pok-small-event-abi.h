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

#ifndef POK_SMALL_EVENT_ABI_H
#define POK_SMALL_EVENT_ABI_H

#include <types.h>

enum {
  POK_SMALL_EVENT_STATE_SVC = 713,
  POK_SMALL_EVENT_WAIT_SVC = 714,
  POK_SMALL_EVENT_WAIT_NS_SVC = 715,
  POK_SMALL_EVENT_WAITER_COUNT_SVC = 716,
  POK_SMALL_BLACKBOARD_WAITER_COUNT_SVC = 717,
  POK_SMALL_EVENT_STATUS_SVC = 718
};
enum { POK_SMALL_EVENT_POLL, POK_SMALL_EVENT_SET, POK_SMALL_EVENT_RESET };

typedef struct {
  uint32_t up;
  uint32_t count;
} pok_small_event_status_t;

typedef struct {
  uint32_t copy_lock;
  uint32_t count;
} pok_small_blackboard_waiters_t;

#endif
