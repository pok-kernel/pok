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

#ifdef POK_NEEDS_ARINC653_SAMPLING

#include <arinc653/sampling.h>
#include <arinc653/types.h>
#if defined(__arm__) || defined(POK_ARCH_RISCV)
#include <arinc653/arm-sampling.h>
#include <core/syscall.h>

static RETURN_CODE_TYPE call(enum arm_sampling_op op,
                             struct arm_sampling_request req) {
  return (RETURN_CODE_TYPE)pok_syscall2((pok_syscall_id_t)ARM_SAMPLING_SVC, op,
                                        (uint32_t)&req);
}

void CREATE_SAMPLING_PORT(SAMPLING_PORT_NAME_TYPE name,
                          MESSAGE_SIZE_TYPE length,
                          PORT_DIRECTION_TYPE direction,
                          SYSTEM_TIME_TYPE period, SAMPLING_PORT_ID_TYPE *id,
                          RETURN_CODE_TYPE *rc) {
  *rc = call(SAMPLING_CREATE,
             (struct arm_sampling_request){.id = (uint32_t)id,
                                           .address = (uint32_t)name,
                                           .length = length,
                                           .direction = direction,
                                           .refresh = period});
}

void WRITE_SAMPLING_MESSAGE(SAMPLING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                            MESSAGE_SIZE_TYPE length, RETURN_CODE_TYPE *rc) {
  *rc = call(SAMPLING_WRITE,
             (struct arm_sampling_request){
                 .id = id, .address = (uint32_t)data, .length = length});
}

void READ_SAMPLING_MESSAGE(SAMPLING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                           MESSAGE_SIZE_TYPE *length, VALIDITY_TYPE *valid,
                           RETURN_CODE_TYPE *rc) {
  uint32_t validity;
  *rc = call(SAMPLING_READ,
             (struct arm_sampling_request){.id = id,
                                           .address = (uint32_t)data,
                                           .length = (uint32_t)length,
                                           .validity = (uint32_t)&validity});
  if (*rc == NO_ERROR || *rc == NO_ACTION)
    *valid = (VALIDITY_TYPE)validity;
}

void GET_SAMPLING_PORT_ID(SAMPLING_PORT_NAME_TYPE name,
                          SAMPLING_PORT_ID_TYPE *id, RETURN_CODE_TYPE *rc) {
  *rc = call(SAMPLING_ID, (struct arm_sampling_request){
                              .id = (uint32_t)id, .address = (uint32_t)name});
}

void GET_SAMPLING_PORT_STATUS(SAMPLING_PORT_ID_TYPE id,
                              SAMPLING_PORT_STATUS_TYPE *status,
                              RETURN_CODE_TYPE *rc) {
  struct arm_sampling_status result;
  *rc = call(SAMPLING_STATUS, (struct arm_sampling_request){
                                  .id = id, .address = (uint32_t)&result});
  if (*rc == NO_ERROR) {
    status->REFRESH_PERIOD = result.refresh;
    status->MAX_MESSAGE_SIZE = result.size;
    status->PORT_DIRECTION = result.direction;
    status->LAST_MSG_VALIDITY = result.valid;
  }
}
#else
#include <core/partition.h>

#include <middleware/port.h>
#include <types.h>

static RETURN_CODE_TYPE sampling_return_code(pok_ret_t result) {
  switch (result) {
  case POK_ERRNO_OK:
    return NO_ERROR;
  case POK_ERRNO_EMPTY:
  case POK_ERRNO_UNAVAILABLE:
    return NOT_AVAILABLE;
  case POK_ERRNO_MODE:
  case POK_ERRNO_DIRECTION:
    return INVALID_MODE;
  default:
    return INVALID_PARAM;
  }
}

void CREATE_SAMPLING_PORT(
    /*in */ SAMPLING_PORT_NAME_TYPE SAMPLING_PORT_NAME,
    /*in */ MESSAGE_SIZE_TYPE MAX_MESSAGE_SIZE,
    /*in */ PORT_DIRECTION_TYPE PORT_DIRECTION,
    /*in */ SYSTEM_TIME_TYPE REFRESH_PERIOD,
    /*out*/ SAMPLING_PORT_ID_TYPE *SAMPLING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_port_direction_t core_direction;
  pok_port_id_t core_id;
  pok_ret_t core_ret;
  pok_partition_mode_t mode;
  if (pok_current_partition_get_operating_mode(&mode) != POK_ERRNO_OK ||
      mode == POK_PARTITION_MODE_NORMAL) {
    *RETURN_CODE = INVALID_MODE;
    return;
  }
  if (MAX_MESSAGE_SIZE <= 0 || REFRESH_PERIOD < 0) {
    *RETURN_CODE = INVALID_CONFIG;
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
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  core_ret = pok_port_sampling_create(SAMPLING_PORT_NAME, MAX_MESSAGE_SIZE,
                                      core_direction, REFRESH_PERIOD, &core_id);

  *SAMPLING_PORT_ID = core_id;

  *RETURN_CODE = sampling_return_code(core_ret);
}

void WRITE_SAMPLING_MESSAGE(
    /*in */ SAMPLING_PORT_ID_TYPE SAMPLING_PORT_ID,
    /*in */ MESSAGE_ADDR_TYPE MESSAGE_ADDR, /* by reference */
    /*in */ MESSAGE_SIZE_TYPE LENGTH,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;

  if (LENGTH <= 0) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = pok_port_sampling_write(SAMPLING_PORT_ID, MESSAGE_ADDR, LENGTH);
  *RETURN_CODE = sampling_return_code(core_ret);
}

void READ_SAMPLING_MESSAGE(
    /*in */ SAMPLING_PORT_ID_TYPE SAMPLING_PORT_ID,
    /*out*/ MESSAGE_ADDR_TYPE MESSAGE_ADDR,
    /*out*/ MESSAGE_SIZE_TYPE *LENGTH,
    /*out*/ VALIDITY_TYPE *VALIDITY,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  core_ret =
      pok_port_sampling_read(SAMPLING_PORT_ID, MESSAGE_ADDR,
                             (pok_port_size_t *)LENGTH, (pok_bool_t *)VALIDITY);
  *RETURN_CODE = sampling_return_code(core_ret);
}

void GET_SAMPLING_PORT_ID(
    /*in */ SAMPLING_PORT_NAME_TYPE SAMPLING_PORT_NAME,
    /*out*/ SAMPLING_PORT_ID_TYPE *SAMPLING_PORT_ID,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  pok_port_id_t id;

  core_ret = pok_port_sampling_id(SAMPLING_PORT_NAME, &id);
  if (core_ret == POK_ERRNO_OK) {
    *SAMPLING_PORT_ID = id;
    *RETURN_CODE = NO_ERROR;
  } else {
    *RETURN_CODE = INVALID_CONFIG;
  }
}

void GET_SAMPLING_PORT_STATUS(
    /*in */ SAMPLING_PORT_ID_TYPE SAMPLING_PORT_ID,
    /*out*/ SAMPLING_PORT_STATUS_TYPE *SAMPLING_PORT_STATUS,
    /*out*/ RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  pok_port_sampling_status_t status;

  core_ret = pok_port_sampling_status(SAMPLING_PORT_ID, &status);
  *RETURN_CODE = sampling_return_code(core_ret);
  if (core_ret == POK_ERRNO_OK) {
    SAMPLING_PORT_STATUS->REFRESH_PERIOD = status.refresh;
    SAMPLING_PORT_STATUS->MAX_MESSAGE_SIZE = status.size;
    SAMPLING_PORT_STATUS->PORT_DIRECTION =
        status.direction == POK_PORT_DIRECTION_OUT ? SOURCE : DESTINATION;
    SAMPLING_PORT_STATUS->LAST_MSG_VALIDITY = status.validity ? VALID : INVALID;
  }
}

#endif /* __arm__ */
#endif
