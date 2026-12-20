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

enum { POK_SMALL_EVENT_STATE_SVC = 713, POK_SMALL_EVENT_WAIT_SVC = 714 };
enum { POK_SMALL_EVENT_POLL, POK_SMALL_EVENT_SET, POK_SMALL_EVENT_RESET };
static pok_ret_t small_event_operation(pok_event_id_t id, uint32_t op) {
  return pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_STATE_SVC, id, op);
}
#endif

static void set_event_state(EVENT_ID_TYPE id, pok_bool_t up,
                            RETURN_CODE_TYPE *rc) {
  CHECK_EVENTS_INIT
  *rc = INVALID_CONFIG;
  if (id < 0 || id >= POK_CONFIG_ARINC653_NB_EVENTS)
    return;

  pok_arinc653_event_layer_t *event = &pok_arinc653_events_layers[id];
  *rc = NOT_AVAILABLE;
  if (!event->ready)
    return;

  *rc = INVALID_PARAM;
#if defined(POK_ARCH_ARM) || defined(POK_ARCH_RISCV)
  if (small_event_operation(event->core_id,
                            up ? POK_SMALL_EVENT_SET : POK_SMALL_EVENT_RESET) ==
      POK_ERRNO_OK)
    *rc = NO_ERROR;
  return;
#endif
  if (pok_event_lock(event->core_id) != POK_ERRNO_OK)
    return;

  event->up = up;
  pok_ret_t result = up ? pok_event_broadcast(event->core_id) : POK_ERRNO_OK;
  if (pok_event_unlock(event->core_id) == POK_ERRNO_OK &&
      result == POK_ERRNO_OK)
    *rc = NO_ERROR;
}

void SET_EVENT(EVENT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  set_event_state(id, TRUE, rc);
}

void RESET_EVENT(EVENT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  set_event_state(id, FALSE, rc);
}

void WAIT_EVENT(EVENT_ID_TYPE EVENT_ID, SYSTEM_TIME_TYPE TIME_OUT,
                RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;

  *RETURN_CODE = INVALID_PARAM;

  CHECK_EVENTS_INIT

  if (EVENT_ID < 0 || EVENT_ID >= POK_CONFIG_ARINC653_NB_EVENTS) {
    *RETURN_CODE = INVALID_CONFIG;
    return;
  }

  if (pok_arinc653_events_layers[EVENT_ID].ready == 0) {
    *RETURN_CODE = NOT_AVAILABLE;
    return;
  }

  if (TIME_OUT < INFINITE_TIME_VALUE)
    return;

  const pok_event_id_t core_id = pok_arinc653_events_layers[EVENT_ID].core_id;
#if defined(POK_ARCH_ARM) || defined(POK_ARCH_RISCV)
  if (TIME_OUT == 0)
    core_ret = small_event_operation(core_id, POK_SMALL_EVENT_POLL);
  else if (TIME_OUT > 0) {
    const uint64_t us = ((uint64_t)TIME_OUT + 999) / 1000;
    if (us > 0xffffffffu)
      return;
    core_ret = pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_WAIT_SVC, core_id,
                            (uint32_t)us);
  } else
    core_ret =
        pok_syscall2((pok_syscall_id_t)POK_SMALL_EVENT_WAIT_SVC, core_id, 0);
  if (core_ret == POK_ERRNO_OK)
    *RETURN_CODE = NO_ERROR;
  else if (core_ret == POK_ERRNO_UNAVAILABLE)
    *RETURN_CODE = NOT_AVAILABLE;
  else if (core_ret == POK_ERRNO_TIMEOUT)
    *RETURN_CODE = TIMED_OUT;
  return;
#endif

  const uint64_t timeout_us =
      TIME_OUT == INFINITE_TIME_VALUE ? 0 : ((uint64_t)TIME_OUT + 999) / 1000;
  if (pok_event_lock(core_id) != POK_ERRNO_OK)
    return;
  if (pok_arinc653_events_layers[EVENT_ID].up || TIME_OUT == 0) {
    const pok_bool_t up = pok_arinc653_events_layers[EVENT_ID].up;
    if (pok_event_unlock(core_id) == POK_ERRNO_OK)
      *RETURN_CODE = up ? NO_ERROR : NOT_AVAILABLE;
    return;
  }
  core_ret = pok_event_wait_apex(core_id, timeout_us);
#ifdef __sparc__
  /* A queued wait releases this lock; trap exit returns its final result. */
  if (core_ret != POK_ERRNO_OK && core_ret != POK_ERRNO_TIMEOUT)
#endif
    if (pok_event_unlock(core_id) != POK_ERRNO_OK)
      return;

  switch (core_ret) {
  case POK_ERRNO_OK:
    *RETURN_CODE = NO_ERROR;
    break;

  case POK_ERRNO_TIMEOUT:
    *RETURN_CODE = TIMED_OUT;
    break;

  default:
    *RETURN_CODE = INVALID_PARAM;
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
