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
#ifdef __arm__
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
  *rc = timeout ? INVALID_PARAM
                : call(FIFO_SEND, (struct arm_fifo_request){id, (uint32_t)data,
                                                            size, 0, 0, 0});
}

void RECEIVE_QUEUING_MESSAGE(QUEUING_PORT_ID_TYPE id, SYSTEM_TIME_TYPE timeout,
                             MESSAGE_ADDR_TYPE data, MESSAGE_SIZE_TYPE *size,
                             RETURN_CODE_TYPE *rc) {
  *rc = timeout
            ? INVALID_PARAM
            : call(FIFO_RECV, (struct arm_fifo_request){
                                  id, (uint32_t)data, (uint32_t)size, 0, 0, 0});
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

  core_ret = pok_port_queueing_create(
      QUEUING_PORT_NAME, MAX_MESSAGE_SIZE * MAX_NB_MESSAGE, core_direction,
      core_discipline, &core_id);

  *QUEUING_PORT_ID = core_id;
  *return_code = core_ret;
}

void SEND_QUEUING_MESSAGE(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*in */ MESSAGE_ADDR_TYPE MESSAGE_ADDR, /* by reference */
    /*in */ MESSAGE_SIZE_TYPE LENGTH,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;

  core_ret =
      pok_port_queueing_send(QUEUING_PORT_ID, MESSAGE_ADDR, LENGTH, TIME_OUT);

  *return_code = core_ret;
}

void RECEIVE_QUEUING_MESSAGE(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*in */ SYSTEM_TIME_TYPE TIME_OUT,
    /*out*/ MESSAGE_ADDR_TYPE MESSAGE_ADDR,
    /*out*/ MESSAGE_SIZE_TYPE *LENGTH,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  SYSTEM_TIME_TYPE pok_timeout = TIME_OUT;
  if (TIME_OUT == INFINITE_TIME_VALUE) {
    pok_timeout = 0;
  }

  core_ret = pok_port_queueing_receive(QUEUING_PORT_ID, pok_timeout, *LENGTH,
                                       MESSAGE_ADDR, (pok_port_size_t *)LENGTH);

  if (core_ret == POK_ERRNO_EMPTY)
    core_ret = NOT_AVAILABLE;
  *return_code = core_ret;
}

void GET_QUEUING_PORT_ID(
    /*in */ QUEUING_PORT_NAME_TYPE QUEUING_PORT_NAME,
    /*out*/ QUEUING_PORT_ID_TYPE *QUEUING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;

  core_ret = pok_port_queueing_id(QUEUING_PORT_NAME, *QUEUING_PORT_ID);
  *return_code = core_ret;
}

void GET_QUEUING_PORT_STATUS(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*out*/ QUEUING_PORT_STATUS_TYPE *QUEUING_PORT_STATUS,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  pok_port_queueing_status_t status;

  core_ret = pok_port_queueing_id(QUEUING_PORT_ID, &status);
  QUEUING_PORT_STATUS->NB_MESSAGE = status.nb_messages;
#warning TBSL : commented to have it compile
  // QUEUING_PORT_STATUS->MAX_NB_MESSAGE = status.g;
  QUEUING_PORT_STATUS->MAX_MESSAGE_SIZE = status.size;
  QUEUING_PORT_STATUS->PORT_DIRECTION = status.direction;
  QUEUING_PORT_STATUS->WAITING_PROCESSES = status.waiting_processes;
  *return_code = core_ret;
}

void CLEAR_QUEUING_PORT(
    /*in */ QUEUING_PORT_ID_TYPE QUEUING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *return_code) {
  (void)QUEUING_PORT_ID;
  *return_code = NOT_AVAILABLE;
}

#endif

#endif /* POK_NEEDS_ARINC653_QUEUEING */
