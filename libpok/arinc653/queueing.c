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

#include <core/dependencies.h>

#ifdef POK_NEEDS_ARINC653_QUEUEING

#include <arinc653/queueing.h>
#include <arinc653/types.h>
#if defined(__arm__) || defined(__riscv)
#include <arinc653/arm-fifo.h>
#include <core/syscall.h>

static RETURN_CODE_TYPE call(enum arm_fifo_op op, struct arm_fifo_request req) {
  return (RETURN_CODE_TYPE)pok_syscall2((pok_syscall_id_t)ARM_FIFO_SVC, op,
                                        (uint32_t)&req);
}

void CREATE_QUEUING_PORT(QUEUING_PORT_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                         MESSAGE_RANGE_TYPE depth,
                         PORT_DIRECTION_TYPE direction,
                         QUEUING_DISCIPLINE_TYPE discipline,
                         QUEUING_PORT_ID_TYPE *id, RETURN_CODE_TYPE *rc) {
  *rc = call(FIFO_CREATE,
             (struct arm_fifo_request){(uint32_t)id, (uint32_t)name, size,
                                       depth, direction, discipline});
}

void SEND_QUEUING_MESSAGE(QUEUING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                          MESSAGE_SIZE_TYPE size, SYSTEM_TIME_TYPE timeout,
                          RETURN_CODE_TYPE *rc) {
  uint64_t ticks = timeout;
  *rc = timeout < INFINITE_TIME_VALUE
            ? INVALID_PARAM
            : call(FIFO_SEND,
                   (struct arm_fifo_request){id, (uint32_t)data, size,
                                             (uint32_t)ticks, ticks >> 32, 0});
}

void RECEIVE_QUEUING_MESSAGE(QUEUING_PORT_ID_TYPE id, SYSTEM_TIME_TYPE timeout,
                             MESSAGE_ADDR_TYPE data, MESSAGE_SIZE_TYPE *size,
                             RETURN_CODE_TYPE *rc) {
  uint64_t ticks = timeout;
  *rc = timeout < INFINITE_TIME_VALUE
            ? INVALID_PARAM
            : call(FIFO_RECV,
                   (struct arm_fifo_request){id, (uint32_t)data, (uint32_t)size,
                                             (uint32_t)ticks, ticks >> 32, 0});
}

void GET_QUEUING_PORT_ID(QUEUING_PORT_NAME_TYPE name, QUEUING_PORT_ID_TYPE *id,
                         RETURN_CODE_TYPE *rc) {
  *rc = call(FIFO_ID, (struct arm_fifo_request){(uint32_t)id, (uint32_t)name, 0,
                                                0, 0, 0});
}

void GET_QUEUING_PORT_STATUS(QUEUING_PORT_ID_TYPE id,
                             QUEUING_PORT_STATUS_TYPE *status,
                             RETURN_CODE_TYPE *rc) {
  _Static_assert(sizeof(*status) == sizeof(struct arm_fifo_status),
                 "FIFO status ABI");
  *rc = call(FIFO_STATUS,
             (struct arm_fifo_request){id, (uint32_t)status, 0, 0, 0, 0});
}

void CLEAR_QUEUING_PORT(QUEUING_PORT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  *rc = call(FIFO_CLEAR, (struct arm_fifo_request){id, 0, 0, 0, 0, 0});
}
#else
#include <middleware/port.h>
#include <types.h>

static RETURN_CODE_TYPE transfer_result(pok_ret_t result) {
  switch (result) {
  case POK_ERRNO_OK:
    return NO_ERROR;
  case POK_ERRNO_EMPTY:
  case POK_ERRNO_FULL:
    return NOT_AVAILABLE;
  case POK_ERRNO_MODE:
  case POK_ERRNO_DIRECTION:
  case POK_ERRNO_EPERM:
    return INVALID_MODE;
  case POK_ERRNO_TIMEOUT:
    return TIMED_OUT;
  default:
    return INVALID_PARAM;
  }
}

void CREATE_QUEUING_PORT(
    /*in */ QUEUING_PORT_NAME_TYPE QUEUING_PORT_NAME,
    /*in */ MESSAGE_SIZE_TYPE MAX_MESSAGE_SIZE,
    /*in */ MESSAGE_RANGE_TYPE MAX_NB_MESSAGE,
    /*in */ PORT_DIRECTION_TYPE PORT_DIRECTION,
    /*in */ QUEUING_DISCIPLINE_TYPE QUEUING_DISCIPLINE,
    /*out*/ QUEUING_PORT_ID_TYPE *QUEUING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  pok_port_direction_t core_direction;
  pok_port_queueing_discipline_t core_discipline;
  pok_port_id_t core_id;

  switch (QUEUING_DISCIPLINE) {
  case PRIORITY:
    core_discipline = POK_QUEUEING_DISCIPLINE_PRIORITY;
    break;

  case FIFO:
    core_discipline = POK_QUEUEING_DISCIPLINE_FIFO;
    break;

  default:
    *return_code = INVALID_PARAM;
    return;
  }

  switch (PORT_DIRECTION) {
  case SOURCE:
    core_direction = POK_PORT_DIRECTION_OUT;
    break;

  case DESTINATION:
    core_direction = POK_PORT_DIRECTION_IN;
    break;

  default:
    *return_code = INVALID_PARAM;
    return;
  }

  if (MAX_MESSAGE_SIZE <= 0 || MAX_NB_MESSAGE <= 0) {
    *return_code = INVALID_CONFIG;
    return;
  }
  const pok_queueing_framed_config_t config = {MAX_MESSAGE_SIZE, MAX_NB_MESSAGE,
                                               core_direction, core_discipline};
  core_ret = pok_syscall3(POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE_FRAMED,
                          (uint32_t)QUEUING_PORT_NAME, (uint32_t)&config,
                          (uint32_t)&core_id);

  if (core_ret == POK_ERRNO_OK)
    *QUEUING_PORT_ID = core_id;
  *return_code = core_ret == POK_ERRNO_OK            ? NO_ERROR
                 : core_ret == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE
                                                     : INVALID_CONFIG;
}

#ifdef __sparc__
#include <core/time.h>

static pok_ret_t sparc_framed_transfer(pok_syscall_id_t call, uint32_t port,
                                       uint32_t data, uint32_t length,
                                       uint64_t timeout) {
  const bool_t finite = timeout != 0 && timeout != ~(uint64_t)0;
  pok_time_t started = 0;
  if (finite && pok_time_gettick(&started) != POK_ERRNO_OK)
    return POK_ERRNO_EINVAL;
  uint64_t remaining = timeout;
  for (;;) {
    const pok_ret_t result = pok_syscall5(call, port, data, length,
                                          (uint32_t)remaining, remaining >> 32);
    if (result != POK_ERRNO_QUEUE_RETRY)
      return result;
    if (finite) {
      pok_time_t now;
      if (pok_time_gettick(&now) != POK_ERRNO_OK)
        return POK_ERRNO_EINVAL;
      if (now - started >= timeout)
        return POK_ERRNO_TIMEOUT;
      remaining = timeout - (now - started);
    }
  }
}
#endif

void SEND_QUEUING_MESSAGE(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*in */ MESSAGE_ADDR_TYPE MESSAGE_ADDR, /* by reference */
    /*in */ MESSAGE_SIZE_TYPE LENGTH,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  if (QUEUING_PORT_ID < 0 || LENGTH <= 0 || TIME_OUT < INFINITE_TIME_VALUE) {
    *return_code = INVALID_PARAM;
    return;
  }
  const uint64_t timeout = TIME_OUT;
#ifdef __sparc__
  const pok_ret_t result = sparc_framed_transfer(
      POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED, QUEUING_PORT_ID,
      (uint32_t)MESSAGE_ADDR, LENGTH, timeout);
#else
  const pok_ret_t result = pok_syscall5(
      POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED, QUEUING_PORT_ID,
      (uint32_t)MESSAGE_ADDR, LENGTH, (uint32_t)timeout, timeout >> 32);
#endif
  *return_code = transfer_result(result);
}

void RECEIVE_QUEUING_MESSAGE(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ MESSAGE_ADDR_TYPE MESSAGE_ADDR,
    /*out*/ MESSAGE_SIZE_TYPE *LENGTH,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  if (QUEUING_PORT_ID < 0 || TIME_OUT < INFINITE_TIME_VALUE) {
    *return_code = INVALID_PARAM;
    return;
  }
  const uint64_t timeout = TIME_OUT;
  pok_port_size_t length;
#ifdef __sparc__
  const pok_ret_t result = sparc_framed_transfer(
      POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE_FRAMED, QUEUING_PORT_ID,
      (uint32_t)MESSAGE_ADDR, (uint32_t)&length, timeout);
#else
  const pok_ret_t result =
      pok_syscall5(POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE_FRAMED,
                   QUEUING_PORT_ID, (uint32_t)MESSAGE_ADDR, (uint32_t)&length,
                   (uint32_t)timeout, timeout >> 32);
#endif
  *return_code = transfer_result(result);
  if (result == POK_ERRNO_OK)
    *LENGTH = length;
}

void GET_QUEUING_PORT_ID(
    /*in */ QUEUING_PORT_NAME_TYPE QUEUING_PORT_NAME,
    /*out*/ QUEUING_PORT_ID_TYPE *QUEUING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_port_id_t id;
  pok_ret_t result = pok_port_queueing_id(QUEUING_PORT_NAME, &id);
  if (result == POK_ERRNO_OK) {
    *QUEUING_PORT_ID = id;
    *return_code = NO_ERROR;
  } else {
    *return_code = INVALID_CONFIG;
  }
}

void GET_QUEUING_PORT_STATUS(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*out*/ QUEUING_PORT_STATUS_TYPE *QUEUING_PORT_STATUS,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  if (QUEUING_PORT_ID < 0) {
    *return_code = INVALID_PARAM;
    return;
  }
  pok_queueing_framed_status_t status;
  const pok_ret_t result =
      pok_syscall2(POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS_FRAMED,
                   QUEUING_PORT_ID, (uint32_t)&status);
  *return_code = transfer_result(result);
  if (result == POK_ERRNO_OK)
    *QUEUING_PORT_STATUS = (QUEUING_PORT_STATUS_TYPE){
        .NB_MESSAGE = status.messages,
        .MAX_NB_MESSAGE = status.max_messages,
        .MAX_MESSAGE_SIZE = status.max_message_size,
        .PORT_DIRECTION =
            status.direction == POK_PORT_DIRECTION_OUT ? SOURCE : DESTINATION,
        .WAITING_PROCESSES = status.waiters,
    };
}

void CLEAR_QUEUING_PORT(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  (void)QUEUING_PORT_ID;
  *return_code = NOT_AVAILABLE;
}

#endif

#endif /* POK_NEEDS_ARINC653_QUEUEING */
