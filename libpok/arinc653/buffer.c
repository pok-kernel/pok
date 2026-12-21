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

#ifdef POK_NEEDS_ARINC653_BUFFER
#include <arinc653/buffer.h>
#include <arinc653/types.h>

#include "time-conversion.h"

#include <middleware/buffer.h>
#include <middleware/port.h>
#include <types.h>

/* The native buffer API takes microseconds; preserve its zero and infinite
 * sentinels. Round positive APEX waits up so they remain blocking waits. */
static uint64_t buffer_timeout_us(SYSTEM_TIME_TYPE timeout) {
  return timeout > 0 ? apex_ns_to_us_ceil(timeout) : (uint64_t)timeout;
}

#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
static bool_t backend_id_valid(BUFFER_ID_TYPE id) {
  return id >= 0 && id < POK_CONFIG_NB_BUFFERS;
}

static bool_t backend_size_valid(MESSAGE_SIZE_TYPE size,
                                 MESSAGE_RANGE_TYPE count) {
  return size && count && (uint64_t)size <= POK_BUFFER_STORAGE_CAPACITY &&
         (uint64_t)count <= POK_BUFFER_STORAGE_CAPACITY / size;
}

static pok_ret_t backend_create(BUFFER_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                                MESSAGE_RANGE_TYPE count,
                                pok_queueing_discipline_t discipline,
                                pok_buffer_id_t *id) {
  return pok_buffer_create(name, (pok_port_size_t)size * count, size,
                           discipline, id);
}

static pok_ret_t backend_lookup(BUFFER_NAME_TYPE name, pok_buffer_id_t *id) {
  const pok_ret_t result = pok_buffer_id(name, id);
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}

static pok_ret_t backend_status(BUFFER_ID_TYPE id,
                                pok_buffer_status_t *status) {
  const pok_ret_t result = pok_buffer_status(id, status);
  return result == POK_ERRNO_UNAVAILABLE ? POK_ERRNO_EINVAL : result;
}
#else
static bool_t backend_id_valid(BUFFER_ID_TYPE id) {
  (void)id;
  return TRUE;
}

static bool_t backend_size_valid(MESSAGE_SIZE_TYPE size,
                                 MESSAGE_RANGE_TYPE count) {
  (void)size;
  (void)count;
  return TRUE;
}

static pok_ret_t backend_create(BUFFER_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                                MESSAGE_RANGE_TYPE count,
                                pok_queueing_discipline_t discipline,
                                pok_buffer_id_t *id) {
  return pok_buffer_create(name, size * count, size, discipline, id);
}

static pok_ret_t backend_lookup(BUFFER_NAME_TYPE name, pok_buffer_id_t *id) {
  (void)name;
  (void)id;
  return POK_ERRNO_UNAVAILABLE;
}

static pok_ret_t backend_status(BUFFER_ID_TYPE id,
                                pok_buffer_status_t *status) {
  (void)id;
  (void)status;
  return POK_ERRNO_UNAVAILABLE;
}
#endif

static RETURN_CODE_TYPE buffer_result(pok_ret_t result) {
  switch (result) {
  case POK_ERRNO_OK:
    return NO_ERROR;
  case POK_ERRNO_EMPTY:
  case POK_ERRNO_FULL:
    return NOT_AVAILABLE;
  case POK_ERRNO_TIMEOUT:
    return TIMED_OUT;
  default:
    return INVALID_PARAM;
  }
}

void CREATE_BUFFER(
    /*in */ BUFFER_NAME_TYPE BUFFER_NAME,
    /*in */ MESSAGE_SIZE_TYPE MAX_MESSAGE_SIZE,
    /*in */ MESSAGE_RANGE_TYPE MAX_NB_MESSAGE,
    /*in */ QUEUING_DISCIPLINE_TYPE QUEUING_DISCIPLINE,
    /*out*/ BUFFER_ID_TYPE *BUFFER_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  pok_buffer_id_t core_id;
  pok_queueing_discipline_t core_discipline;

  switch (QUEUING_DISCIPLINE) {
  case PRIORITY:
    core_discipline = POK_QUEUEING_DISCIPLINE_PRIORITY;
    break;

  case FIFO:
    core_discipline = POK_QUEUEING_DISCIPLINE_FIFO;
    break;

  default:
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  if (!backend_size_valid(MAX_MESSAGE_SIZE, MAX_NB_MESSAGE)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = backend_create(BUFFER_NAME, MAX_MESSAGE_SIZE, MAX_NB_MESSAGE,
                            core_discipline, &core_id);

  if (core_ret == POK_ERRNO_OK) {
    *BUFFER_ID = core_id;
    *RETURN_CODE = NO_ERROR;
  } else {
    *RETURN_CODE = core_ret == POK_ERRNO_READY ? NO_ACTION : INVALID_CONFIG;
  }
}

void SEND_BUFFER(
    /*in */ BUFFER_ID_TYPE BUFFER_ID,
    /*in */ MESSAGE_ADDR_TYPE MESSAGE_ADDR, /* by reference */
    /*in */ MESSAGE_SIZE_TYPE LENGTH,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  if (!backend_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = pok_buffer_send_apex(BUFFER_ID, MESSAGE_ADDR, LENGTH,
                                  buffer_timeout_us(TIME_OUT));
  *RETURN_CODE = buffer_result(core_ret);
}

void RECEIVE_BUFFER(
    /*in */ BUFFER_ID_TYPE BUFFER_ID,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ MESSAGE_ADDR_TYPE MESSAGE_ADDR,
    /*out*/ MESSAGE_SIZE_TYPE *LENGTH,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  pok_port_size_t core_size = 0;
  if (!backend_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = pok_buffer_receive_apex(BUFFER_ID, buffer_timeout_us(TIME_OUT),
                                     MESSAGE_ADDR, &core_size);
  *LENGTH = (APEX_INTEGER)core_size;
  *RETURN_CODE = buffer_result(core_ret);
}

void GET_BUFFER_ID(
    /*in */ BUFFER_NAME_TYPE BUFFER_NAME,
    /*out*/ BUFFER_ID_TYPE *BUFFER_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_buffer_id_t id;
  const pok_ret_t rc = backend_lookup(BUFFER_NAME, &id);
  if (rc == POK_ERRNO_OK)
    *BUFFER_ID = id;
  *RETURN_CODE = rc == POK_ERRNO_OK            ? NO_ERROR
                 : rc == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE
                                               : INVALID_CONFIG;
}

void GET_BUFFER_STATUS(
    /*in */ BUFFER_ID_TYPE BUFFER_ID,
    /*out*/ BUFFER_STATUS_TYPE *BUFFER_STATUS,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  if (!backend_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  pok_buffer_status_t status;
  const pok_ret_t rc = backend_status(BUFFER_ID, &status);
  if (rc == POK_ERRNO_OK) {
    BUFFER_STATUS->NB_MESSAGE = status.nb_messages;
    BUFFER_STATUS->MAX_NB_MESSAGE = status.max_messages;
    BUFFER_STATUS->MAX_MESSAGE_SIZE = status.message_size;
    BUFFER_STATUS->WAITING_PROCESSES = status.waiting_processes;
  }
  *RETURN_CODE =
      rc == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE : buffer_result(rc);
}

#endif
