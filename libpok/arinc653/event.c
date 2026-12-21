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

#ifdef POK_NEEDS_ARINC653_EVENT
#include <arinc653/event.h>
#include <arinc653/types.h>

#include "time-conversion.h"

#include <core/event.h> /* For core function */

#include <libc/string.h>

#include <errno.h> /* For POK_ERRNO_... maccros */

#define CHECK_EVENTS_INIT                                                      \
  if (pok_arinc653_events_initialized == 0) {                                  \
    uint16_t bla;                                                              \
    for (bla = 0; bla < POK_CONFIG_ARINC653_NB_EVENTS; bla++) {                \
      pok_arinc653_events_layers[bla].ready = 0;                               \
    }                                                                          \
  }                                                                            \
  pok_arinc653_events_initialized = 1;

bool_t pok_arinc653_events_initialized = 0;

typedef struct {
  pok_event_id_t core_id;
  pok_bool_t ready;
  pok_bool_t up;
} pok_arinc653_event_layer_t;

extern char *pok_arinc653_events_names[POK_CONFIG_ARINC653_NB_EVENTS];
pok_arinc653_event_layer_t
    pok_arinc653_events_layers[POK_CONFIG_ARINC653_NB_EVENTS];

void CREATE_EVENT(EVENT_NAME_TYPE EVENT_NAME, EVENT_ID_TYPE *EVENT_ID,
                  RETURN_CODE_TYPE *RETURN_CODE) {
  RETURN_CODE_TYPE return_code_name;
  pok_event_id_t core_id;
  pok_ret_t core_ret;

  *RETURN_CODE = INVALID_CONFIG;

  CHECK_EVENTS_INIT

  GET_EVENT_ID(EVENT_NAME, EVENT_ID, &return_code_name);

  if (return_code_name == INVALID_CONFIG) {
    *RETURN_CODE = INVALID_CONFIG;
    return;
  }

  if (*EVENT_ID >= POK_CONFIG_ARINC653_NB_EVENTS) {
    *RETURN_CODE = INVALID_CONFIG;
    return;
  }

  if (pok_arinc653_events_layers[*EVENT_ID].ready) {
    *RETURN_CODE = NO_ACTION;
    return;
  }

  core_ret = pok_event_create(&core_id);

  /* DEBUG INFO
  printf("ID=%d\n", core_id);
  */

  if (core_ret != POK_ERRNO_OK) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  pok_arinc653_events_layers[*EVENT_ID].up = FALSE;
  pok_arinc653_events_layers[*EVENT_ID].ready = 1;
  pok_arinc653_events_layers[*EVENT_ID].core_id = core_id;
  *RETURN_CODE = NO_ERROR;
}

#if defined(POK_ARCH_ARM) || defined(POK_ARCH_RISCV)
#include <core/syscall.h>
#include <pok-small-event-abi.h>

static pok_ret_t event_set(pok_arinc653_event_layer_t *event, pok_bool_t up) {
  return pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_STATE_SVC,
                      event->core_id,
                      up ? POK_SMALL_EVENT_SET : POK_SMALL_EVENT_RESET);
}

static pok_ret_t event_wait(pok_arinc653_event_layer_t *event, bool_t poll,
                            uint64_t timeout_us) {
  if (poll)
    return pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_STATE_SVC,
                        event->core_id, POK_SMALL_EVENT_POLL);
  if (timeout_us > 0xffffffffu)
    return POK_ERRNO_EINVAL;
  return pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_WAIT_SVC,
                      event->core_id, (uint32_t)timeout_us);
}
#else
static pok_ret_t event_set(pok_arinc653_event_layer_t *event, pok_bool_t up) {
  if (pok_event_lock(event->core_id) != POK_ERRNO_OK)
    return POK_ERRNO_EINVAL;
  event->up = up;
  pok_ret_t result = up ? pok_event_broadcast(event->core_id) : POK_ERRNO_OK;
  return pok_event_unlock(event->core_id) == POK_ERRNO_OK ? result
                                                          : POK_ERRNO_EINVAL;
}

static pok_ret_t event_wait(pok_arinc653_event_layer_t *event, bool_t poll,
                            uint64_t timeout_us) {
  const pok_event_id_t id = event->core_id;
  if (pok_event_lock(id) != POK_ERRNO_OK)
    return POK_ERRNO_EINVAL;
  if (event->up || poll) {
    const pok_bool_t up = event->up;
    if (pok_event_unlock(id) != POK_ERRNO_OK)
      return POK_ERRNO_EINVAL;
    return up ? POK_ERRNO_OK : POK_ERRNO_UNAVAILABLE;
  }
  const pok_ret_t result = pok_event_wait_apex(id, timeout_us);
#ifdef __sparc__
  /* A queued wait releases this lock; trap exit returns its final result. */
  if (result != POK_ERRNO_OK && result != POK_ERRNO_TIMEOUT)
#endif
    if (pok_event_unlock(id) != POK_ERRNO_OK)
      return POK_ERRNO_EINVAL;
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}
#endif

static RETURN_CODE_TYPE event_lookup(EVENT_ID_TYPE id,
                                     pok_arinc653_event_layer_t **event) {
  CHECK_EVENTS_INIT
  if (id < 0 || id >= POK_CONFIG_ARINC653_NB_EVENTS)
    return INVALID_CONFIG;
  *event = &pok_arinc653_events_layers[id];
  return (*event)->ready ? NO_ERROR : NOT_AVAILABLE;
}

static void set_event_state(EVENT_ID_TYPE id, pok_bool_t up,
                            RETURN_CODE_TYPE *rc) {
  pok_arinc653_event_layer_t *event;
  *rc = event_lookup(id, &event);
  if (*rc == NO_ERROR && event_set(event, up) != POK_ERRNO_OK)
    *rc = INVALID_PARAM;
}

void SET_EVENT(EVENT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  set_event_state(id, TRUE, rc);
}

void RESET_EVENT(EVENT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  set_event_state(id, FALSE, rc);
}

void WAIT_EVENT(EVENT_ID_TYPE id, SYSTEM_TIME_TYPE timeout,
                RETURN_CODE_TYPE *rc) {
  pok_arinc653_event_layer_t *event;
  *rc = event_lookup(id, &event);
  if (*rc != NO_ERROR)
    return;
  *rc = INVALID_PARAM;
  if (timeout < INFINITE_TIME_VALUE)
    return;
  const uint64_t timeout_us =
      timeout == INFINITE_TIME_VALUE ? 0 : apex_ns_to_us_ceil(timeout);
  switch (event_wait(event, timeout == 0, timeout_us)) {
  case POK_ERRNO_OK:
    *rc = NO_ERROR;
    break;
  case POK_ERRNO_UNAVAILABLE:
    *rc = NOT_AVAILABLE;
    break;
  case POK_ERRNO_TIMEOUT:
    *rc = TIMED_OUT;
    break;
  default:
    break;
  }
}

void GET_EVENT_ID(EVENT_NAME_TYPE EVENT_NAME, EVENT_ID_TYPE *EVENT_ID,
                  RETURN_CODE_TYPE *RETURN_CODE) {
  uint16_t i;

  *RETURN_CODE = INVALID_CONFIG;

  CHECK_EVENTS_INIT

  for (i = 0; i < POK_CONFIG_ARINC653_NB_EVENTS; i++) {
    if (strcmp(EVENT_NAME, pok_arinc653_events_names[i]) == 0) {
      *EVENT_ID = i;
      *RETURN_CODE = NO_ERROR;
      return;
    }
  }
}

void GET_EVENT_STATUS(EVENT_ID_TYPE EVENT_ID, EVENT_STATUS_TYPE *EVENT_STATUS,
                      RETURN_CODE_TYPE *RETURN_CODE) {
  (void)EVENT_ID;
  (void)EVENT_STATUS;
  (void)RETURN_CODE;
}

#endif
