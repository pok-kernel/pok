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

#ifdef POK_NEEDS_ARINC653_BLACKBOARD

#include <arinc653/blackboard.h>
#include <arinc653/types.h>

#include "time-conversion.h"

#include <middleware/blackboard.h>

#if defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) ||                        \
    defined(POK_NEEDS_BLACKBOARD_BLOCKING)
static bool_t backend_id_valid(BLACKBOARD_ID_TYPE id) {
  return id >= 0 && id < POK_CONFIG_NB_BLACKBOARDS;
}

static pok_ret_t backend_lookup(BLACKBOARD_NAME_TYPE name,
                                pok_blackboard_id_t *id) {
  const pok_ret_t result = pok_blackboard_id(name, id);
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}

static pok_ret_t backend_status(BLACKBOARD_ID_TYPE id,
                                pok_blackboard_status_t *status) {
  const pok_ret_t result = pok_blackboard_status(id, status);
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}

static pok_ret_t backend_clear(BLACKBOARD_ID_TYPE id) {
  const pok_ret_t result = pok_blackboard_clear(id);
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}
#else
static bool_t backend_id_valid(BLACKBOARD_ID_TYPE id) {
  (void)id;
  return TRUE;
}

static pok_ret_t backend_lookup(BLACKBOARD_NAME_TYPE name,
                                pok_blackboard_id_t *id) {
  (void)name;
  (void)id;
  return POK_ERRNO_UNAVAILABLE;
}

static pok_ret_t backend_status(BLACKBOARD_ID_TYPE id,
                                pok_blackboard_status_t *status) {
  (void)id;
  (void)status;
  return POK_ERRNO_UNAVAILABLE;
}

static pok_ret_t backend_clear(BLACKBOARD_ID_TYPE id) {
  (void)id;
  return POK_ERRNO_UNAVAILABLE;
}
#endif

static RETURN_CODE_TYPE blackboard_result(pok_ret_t result) {
  switch (result) {
  case POK_ERRNO_OK:
    return NO_ERROR;
  case POK_ERRNO_EMPTY:
    return NOT_AVAILABLE;
  case POK_ERRNO_TIMEOUT:
    return TIMED_OUT;
  default:
    return INVALID_PARAM;
  }
}

void CREATE_BLACKBOARD(
    /*in */ BLACKBOARD_NAME_TYPE BLACKBOARD_NAME,
    /*in */ MESSAGE_SIZE_TYPE MAX_MESSAGE_SIZE,
    /*out*/ BLACKBOARD_ID_TYPE *BLACKBOARD_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_blackboard_id_t core_id;
  pok_ret_t core_ret;

  core_ret = pok_blackboard_create(BLACKBOARD_NAME, MAX_MESSAGE_SIZE, &core_id);
  if (core_ret == POK_ERRNO_OK) {
    *BLACKBOARD_ID = core_id;
    *RETURN_CODE = NO_ERROR;
  } else {
    *RETURN_CODE = core_ret == POK_ERRNO_READY ? NO_ACTION : INVALID_CONFIG;
  }
}

void DISPLAY_BLACKBOARD(
    /*in */ BLACKBOARD_ID_TYPE BLACKBOARD_ID,
    /*in */ MESSAGE_ADDR_TYPE MESSAGE_ADDR, /* by reference */
    /*in */ MESSAGE_SIZE_TYPE LENGTH,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  if (!backend_id_valid(BLACKBOARD_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  pok_ret_t core_ret;
  core_ret = pok_blackboard_display(BLACKBOARD_ID, MESSAGE_ADDR, LENGTH);
  *RETURN_CODE = blackboard_result(core_ret);
}

void READ_BLACKBOARD(
    /*in */ BLACKBOARD_ID_TYPE BLACKBOARD_ID,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ MESSAGE_ADDR_TYPE MESSAGE_ADDR,
    /*out*/ MESSAGE_SIZE_TYPE *LENGTH,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  if (!backend_id_valid(BLACKBOARD_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  pok_ret_t core_ret;
  pok_port_size_t length;
  if (TIME_OUT < INFINITE_TIME_VALUE) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  const uint64_t timeout_us = TIME_OUT == INFINITE_TIME_VALUE
                                  ? ~(uint64_t)0
                                  : apex_ns_to_us_ceil(TIME_OUT);
  core_ret = pok_blackboard_read_apex(BLACKBOARD_ID, timeout_us, MESSAGE_ADDR,
                                      &length);
  *RETURN_CODE = blackboard_result(core_ret);
  if (core_ret == POK_ERRNO_OK)
    *LENGTH = length;
}

void CLEAR_BLACKBOARD(
    /*in */ BLACKBOARD_ID_TYPE BLACKBOARD_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  if (!backend_id_valid(BLACKBOARD_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  const pok_ret_t rc = backend_clear(BLACKBOARD_ID);
  *RETURN_CODE =
      rc == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE : blackboard_result(rc);
}

void GET_BLACKBOARD_ID(
    /*in */ BLACKBOARD_NAME_TYPE BLACKBOARD_NAME,
    /*out*/ BLACKBOARD_ID_TYPE *BLACKBOARD_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_blackboard_id_t id;
  const pok_ret_t rc = backend_lookup(BLACKBOARD_NAME, &id);
  if (rc == POK_ERRNO_OK)
    *BLACKBOARD_ID = id;
  *RETURN_CODE = rc == POK_ERRNO_OK            ? NO_ERROR
                 : rc == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE
                                               : INVALID_CONFIG;
}

void GET_BLACKBOARD_STATUS(
    /*in */ BLACKBOARD_ID_TYPE BLACKBOARD_ID,
    /*out*/ BLACKBOARD_STATUS_TYPE *BLACKBOARD_STATUS,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  if (!backend_id_valid(BLACKBOARD_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  pok_blackboard_status_t status;
  const pok_ret_t rc = backend_status(BLACKBOARD_ID, &status);
  if (rc == POK_ERRNO_OK) {
    BLACKBOARD_STATUS->EMPTY_INDICATOR = status.empty ? EMPTY : OCCUPIED;
    BLACKBOARD_STATUS->MAX_MESSAGE_SIZE = status.msg_size;
    BLACKBOARD_STATUS->WAITING_PROCESSES = status.waiting_processes;
  }
  *RETURN_CODE =
      rc == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE : blackboard_result(rc);
}
#endif
