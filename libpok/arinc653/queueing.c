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

static RETURN_CODE_TYPE queue_create(char *name, MESSAGE_SIZE_TYPE size,
                                     MESSAGE_RANGE_TYPE depth,
                                     PORT_DIRECTION_TYPE direction,
                                     QUEUING_DISCIPLINE_TYPE discipline,
                                     QUEUING_PORT_ID_TYPE *id) {
  return call(FIFO_CREATE,
              (struct arm_fifo_request){(uint32_t)id, (uint32_t)name, size,
                                        depth, direction, discipline});
}

static RETURN_CODE_TYPE queue_transfer(bool_t send, QUEUING_PORT_ID_TYPE id,
                                       MESSAGE_ADDR_TYPE data,
                                       MESSAGE_SIZE_TYPE size,
                                       MESSAGE_SIZE_TYPE *out,
                                       uint64_t timeout) {
  return call(send ? FIFO_SEND : FIFO_RECV,
              (struct arm_fifo_request){id, (uint32_t)data,
                                        send ? (uint32_t)size : (uint32_t)out,
                                        (uint32_t)timeout, timeout >> 32, 0});
}

static RETURN_CODE_TYPE queue_id(char *name, QUEUING_PORT_ID_TYPE *id) {
  return call(FIFO_ID, (struct arm_fifo_request){(uint32_t)id, (uint32_t)name,
                                                 0, 0, 0, 0});
}

static RETURN_CODE_TYPE queue_status(QUEUING_PORT_ID_TYPE id,
                                     QUEUING_PORT_STATUS_TYPE *status) {
  _Static_assert(sizeof(*status) == sizeof(struct arm_fifo_status),
                 "FIFO status ABI");
  return call(FIFO_STATUS,
              (struct arm_fifo_request){id, (uint32_t)status, 0, 0, 0, 0});
}

static RETURN_CODE_TYPE queue_clear(QUEUING_PORT_ID_TYPE id) {
  return call(FIFO_CLEAR, (struct arm_fifo_request){id, 0, 0, 0, 0, 0});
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

static RETURN_CODE_TYPE queue_create(char *name, MESSAGE_SIZE_TYPE size,
                                     MESSAGE_RANGE_TYPE depth,
                                     PORT_DIRECTION_TYPE direction,
                                     QUEUING_DISCIPLINE_TYPE discipline,
                                     QUEUING_PORT_ID_TYPE *id) {
  pok_port_direction_t core_direction;
  pok_port_queueing_discipline_t core_discipline;
  switch (discipline) {
  case PRIORITY:
    core_discipline = POK_QUEUEING_DISCIPLINE_PRIORITY;
    break;
  case FIFO:
    core_discipline = POK_QUEUEING_DISCIPLINE_FIFO;
    break;
  default:
    return INVALID_CONFIG;
  }

  switch (direction) {
  case SOURCE:
    core_direction = POK_PORT_DIRECTION_OUT;
    break;
  case DESTINATION:
    core_direction = POK_PORT_DIRECTION_IN;
    break;
  default:
    return INVALID_CONFIG;
  }

  if (size <= 0 || depth <= 0)
    return INVALID_CONFIG;
  const pok_queueing_framed_config_t config = {size, depth, core_direction,
                                               core_discipline};
  pok_port_id_t core_id;
  const pok_ret_t ret =
      pok_syscall3(POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE_FRAMED,
                   (uint32_t)name, (uint32_t)&config, (uint32_t)&core_id);
  if (ret == POK_ERRNO_OK || ret == POK_ERRNO_EXISTS)
    *id = core_id;
  return ret == POK_ERRNO_OK       ? NO_ERROR
         : ret == POK_ERRNO_EXISTS ? NO_ACTION
         : ret == POK_ERRNO_MODE   ? INVALID_MODE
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
      if (now - started >= timeout) {
        /* The frame or slot may have been granted before the deadline. */
        const pok_ret_t retry = pok_syscall5(call, port, data, length, 0, 0);
        return (retry == POK_ERRNO_EMPTY || retry == POK_ERRNO_FULL)
                   ? POK_ERRNO_TIMEOUT
                   : retry;
      }
      remaining = timeout - (now - started);
    }
  }
}
#endif

static RETURN_CODE_TYPE queue_transfer(bool_t send, QUEUING_PORT_ID_TYPE id,
                                       MESSAGE_ADDR_TYPE data,
                                       MESSAGE_SIZE_TYPE size,
                                       MESSAGE_SIZE_TYPE *out,
                                       uint64_t timeout) {
  if (id < 0 || (send && size <= 0))
    return INVALID_PARAM;
  const pok_syscall_id_t call =
      send ? POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED
           : POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE_FRAMED;
  pok_port_size_t length;
  const uint32_t arg = send ? (uint32_t)size : (uint32_t)&length;
#ifdef __sparc__
  const pok_ret_t result =
      sparc_framed_transfer(call, id, (uint32_t)data, arg, timeout);
#else
  const pok_ret_t result = pok_syscall5(call, id, (uint32_t)data, arg,
                                        (uint32_t)timeout, timeout >> 32);
#endif
  if (!send && (result == POK_ERRNO_OK || result == POK_ERRNO_MODE))
    *out = length;
  return send && result == POK_ERRNO_SIZE ? INVALID_CONFIG
                                          : transfer_result(result);
}

static RETURN_CODE_TYPE queue_id(char *name, QUEUING_PORT_ID_TYPE *out) {
  pok_port_id_t id;
  if (pok_syscall2(POK_SYSCALL_APEX_QUEUEING_ID, (uint32_t)name,
                   (uint32_t)&id) != POK_ERRNO_OK)
    return INVALID_CONFIG;
  *out = id;
  return NO_ERROR;
}

static RETURN_CODE_TYPE queue_status(QUEUING_PORT_ID_TYPE id,
                                     QUEUING_PORT_STATUS_TYPE *out) {
  if (id < 0)
    return INVALID_PARAM;
  pok_queueing_framed_status_t status;
  const pok_ret_t result = pok_syscall2(
      POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS_FRAMED, id, (uint32_t)&status);
  if (result == POK_ERRNO_OK)
    *out = (QUEUING_PORT_STATUS_TYPE){
        .NB_MESSAGE = status.messages,
        .MAX_NB_MESSAGE = status.max_messages,
        .MAX_MESSAGE_SIZE = status.max_message_size,
        .PORT_DIRECTION =
            status.direction == POK_PORT_DIRECTION_OUT ? SOURCE : DESTINATION,
        .WAITING_PROCESSES = status.waiters,
    };
  return transfer_result(result);
}

static RETURN_CODE_TYPE queue_clear(QUEUING_PORT_ID_TYPE id) {
  if (id < 0)
    return INVALID_PARAM;
  return transfer_result(
      pok_syscall2(POK_SYSCALL_MIDDLEWARE_QUEUEING_CLEAR_FRAMED, id, 0));
}
#endif

void CREATE_QUEUING_PORT(QUEUING_PORT_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                         MESSAGE_RANGE_TYPE depth,
                         PORT_DIRECTION_TYPE direction,
                         QUEUING_DISCIPLINE_TYPE discipline,
                         QUEUING_PORT_ID_TYPE *id, RETURN_CODE_TYPE *rc) {
  *rc = queue_create(name, size, depth, direction, discipline, id);
}

void SEND_QUEUING_MESSAGE(QUEUING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                          MESSAGE_SIZE_TYPE size, SYSTEM_TIME_TYPE timeout,
                          RETURN_CODE_TYPE *rc) {
  *rc = timeout < INFINITE_TIME_VALUE
            ? INVALID_PARAM
            : queue_transfer(TRUE, id, data, size, NULL, (uint64_t)timeout);
}

void RECEIVE_QUEUING_MESSAGE(QUEUING_PORT_ID_TYPE id, SYSTEM_TIME_TYPE timeout,
                             MESSAGE_ADDR_TYPE data, MESSAGE_SIZE_TYPE *size,
                             RETURN_CODE_TYPE *rc) {
  *rc = timeout < INFINITE_TIME_VALUE
            ? INVALID_PARAM
            : queue_transfer(FALSE, id, data, 0, size, (uint64_t)timeout);
  if (*rc == NOT_AVAILABLE || *rc == TIMED_OUT)
    *size = 0;
}

void GET_QUEUING_PORT_ID(QUEUING_PORT_NAME_TYPE name, QUEUING_PORT_ID_TYPE *id,
                         RETURN_CODE_TYPE *rc) {
  *rc = queue_id(name, id);
}

void GET_QUEUING_PORT_STATUS(QUEUING_PORT_ID_TYPE id,
                             QUEUING_PORT_STATUS_TYPE *status,
                             RETURN_CODE_TYPE *rc) {
  *rc = queue_status(id, status);
}

void CLEAR_QUEUING_PORT(QUEUING_PORT_ID_TYPE id, RETURN_CODE_TYPE *rc) {
  *rc = queue_clear(id);
}

#endif /* POK_NEEDS_ARINC653_QUEUEING */
