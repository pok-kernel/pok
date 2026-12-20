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
#include <middleware/buffer.h>
#include <middleware/port.h>
#include <types.h>

/* The native buffer API takes microseconds; preserve its zero and infinite
 * sentinels. Round positive APEX waits up so they remain blocking waits. */
static uint64_t buffer_timeout_us(SYSTEM_TIME_TYPE timeout) {
  return timeout > 0 ? ((uint64_t)timeout + 999) / 1000 : (uint64_t)timeout;
}

#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
static bool_t buffer_id_valid(BUFFER_ID_TYPE id) {
  return id >= 0 && id < POK_CONFIG_NB_BUFFERS;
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

#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
  if (!MAX_MESSAGE_SIZE || !MAX_NB_MESSAGE ||
      (uint64_t)MAX_MESSAGE_SIZE > POK_BUFFER_STORAGE_CAPACITY ||
      (uint64_t)MAX_NB_MESSAGE >
          POK_BUFFER_STORAGE_CAPACITY / MAX_MESSAGE_SIZE) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = pok_buffer_create(
      BUFFER_NAME, (pok_port_size_t)MAX_MESSAGE_SIZE * MAX_NB_MESSAGE,
      MAX_MESSAGE_SIZE, core_discipline, &core_id);
#else
  core_ret = pok_buffer_create(BUFFER_NAME, MAX_MESSAGE_SIZE * MAX_NB_MESSAGE,
                               MAX_MESSAGE_SIZE, core_discipline, &core_id);
#endif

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
#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
  if (!buffer_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
#endif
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
#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
  if (!buffer_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
#endif
  core_ret = pok_buffer_receive_apex(BUFFER_ID, buffer_timeout_us(TIME_OUT),
                                     MESSAGE_ADDR, &core_size);
  *LENGTH = (APEX_INTEGER)core_size;
  *RETURN_CODE = buffer_result(core_ret);
}

void GET_BUFFER_ID(
    /*in */ BUFFER_NAME_TYPE BUFFER_NAME,
    /*out*/ BUFFER_ID_TYPE *BUFFER_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
  pok_buffer_id_t id;
  const pok_ret_t rc = pok_buffer_id(BUFFER_NAME, &id);
  if (rc == POK_ERRNO_OK)
    *BUFFER_ID = id;
  *RETURN_CODE = rc == POK_ERRNO_OK ? NO_ERROR : INVALID_CONFIG;
#else
  (void)BUFFER_NAME;
  (void)BUFFER_ID;
  *RETURN_CODE = NOT_AVAILABLE;
#endif
}

void GET_BUFFER_STATUS(
    /*in */ BUFFER_ID_TYPE BUFFER_ID,
    /*out*/ BUFFER_STATUS_TYPE *BUFFER_STATUS,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
#if defined(POK_NEEDS_BUFFER_SINGLE_THREAD_POLL) ||                            \
    defined(POK_NEEDS_BUFFER_BLOCKING)
  if (!buffer_id_valid(BUFFER_ID)) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  pok_buffer_status_t status;
  const pok_ret_t rc = pok_buffer_status(BUFFER_ID, &status);
  if (rc == POK_ERRNO_OK) {
    BUFFER_STATUS->NB_MESSAGE = status.nb_messages;
    BUFFER_STATUS->MAX_NB_MESSAGE = status.max_messages;
    BUFFER_STATUS->MAX_MESSAGE_SIZE = status.message_size;
    BUFFER_STATUS->WAITING_PROCESSES = status.waiting_processes;
  }
  *RETURN_CODE = buffer_result(rc);
#else
  (void)BUFFER_ID;
  (void)BUFFER_STATUS;
  *RETURN_CODE = NOT_AVAILABLE;
#endif
}

#endif
