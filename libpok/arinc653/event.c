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

#include <core/apex-event.h>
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
} pok_arinc653_event_layer_t;

extern char *pok_arinc653_events_names[POK_CONFIG_ARINC653_NB_EVENTS];
pok_arinc653_event_layer_t
    pok_arinc653_events_layers[POK_CONFIG_ARINC653_NB_EVENTS];

static bool_t configured_event_id(const char *name, EVENT_ID_TYPE *id) {
  for (uint16_t i = 0; i < POK_CONFIG_ARINC653_NB_EVENTS; ++i) {
    if (strcmp(name, pok_arinc653_events_names[i]) == 0) {
      *id = i;
      return TRUE;
    }
  }
  return FALSE;
}

void CREATE_EVENT(EVENT_NAME_TYPE EVENT_NAME, EVENT_ID_TYPE *EVENT_ID,
                  RETURN_CODE_TYPE *RETURN_CODE) {
  EVENT_ID_TYPE id;
  pok_event_id_t core_id;
  pok_ret_t core_ret;

  *RETURN_CODE = INVALID_CONFIG;

  CHECK_EVENTS_INIT

  if (!configured_event_id(EVENT_NAME, &id))
    return;

  if (pok_arinc653_events_layers[id].ready) {
    *EVENT_ID = id;
    *RETURN_CODE = NO_ACTION;
    return;
  }

  core_ret = pok_event_create(&core_id);

  if (core_ret != POK_ERRNO_OK) {
    *RETURN_CODE = core_ret == POK_ERRNO_MODE ? INVALID_MODE : INVALID_CONFIG;
    return;
  }

  pok_arinc653_events_layers[id].ready = 1;
  pok_arinc653_events_layers[id].core_id = core_id;
  *EVENT_ID = id;
  *RETURN_CODE = NO_ERROR;
}

static RETURN_CODE_TYPE event_lookup(EVENT_ID_TYPE id,
                                     pok_arinc653_event_layer_t **event) {
  CHECK_EVENTS_INIT
  if (id < 0 || id >= POK_CONFIG_ARINC653_NB_EVENTS ||
      !pok_arinc653_events_layers[id].ready)
    return INVALID_PARAM;
  *event = &pok_arinc653_events_layers[id];
  return NO_ERROR;
}

static void set_event_state(EVENT_ID_TYPE id, pok_bool_t up,
                            RETURN_CODE_TYPE *rc) {
  pok_arinc653_event_layer_t *event;
  *rc = event_lookup(id, &event);
  if (*rc == NO_ERROR &&
      pok_event_apex_operation(event->core_id,
                               up ? LOCKOBJ_OPERATION_EVENT_APEX_SET
                                  : LOCKOBJ_OPERATION_EVENT_APEX_RESET,
                               NULL) != POK_ERRNO_OK)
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
  uint64_t delay = timeout < 0 ? 0 : timeout;
  switch (pok_event_apex_operation(event->core_id,
                                   timeout == 0
                                       ? LOCKOBJ_OPERATION_EVENT_APEX_POLL
                                       : LOCKOBJ_OPERATION_EVENT_APEX_WAIT,
                                   &delay)) {
  case POK_ERRNO_OK:
    *rc = NO_ERROR;
    break;
  case POK_ERRNO_UNAVAILABLE:
    *rc = NOT_AVAILABLE;
    break;
  case POK_ERRNO_MODE:
    *rc = INVALID_MODE;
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
  EVENT_ID_TYPE id;
  *RETURN_CODE = INVALID_CONFIG;
  CHECK_EVENTS_INIT
  if (configured_event_id(EVENT_NAME, &id) &&
      pok_arinc653_events_layers[id].ready) {
    *EVENT_ID = id;
    *RETURN_CODE = NO_ERROR;
  }
}

void GET_EVENT_STATUS(EVENT_ID_TYPE id, EVENT_STATUS_TYPE *status,
                      RETURN_CODE_TYPE *rc) {
  pok_arinc653_event_layer_t *event;
  *rc = event_lookup(id, &event);
  if (*rc != NO_ERROR)
    return;
  uint64_t snapshot = 0;
  const pok_ret_t result = pok_event_apex_operation(
      event->core_id, LOCKOBJ_OPERATION_EVENT_APEX_STATUS, &snapshot);
  if (result != POK_ERRNO_OK) {
    *rc = INVALID_PARAM;
    return;
  }
  *status = (EVENT_STATUS_TYPE){.EVENT_STATE = snapshot & 1u ? UP : DOWN,
                                .WAITING_PROCESSES = snapshot >> 1};
}

#endif
