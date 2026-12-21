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
/* Keep the transport-specific ABI below the public APEX entry points. */
#if defined(__arm__) || defined(POK_ARCH_RISCV)
#include <arinc653/arm-sampling.h>
#include <core/syscall.h>

static RETURN_CODE_TYPE call(enum arm_sampling_op op,
                             struct arm_sampling_request req) {
  return (RETURN_CODE_TYPE)pok_syscall2((pok_syscall_id_t)ARM_SAMPLING_SVC, op,
                                        (uint32_t)&req);
}

static RETURN_CODE_TYPE sampling_create(char *name, MESSAGE_SIZE_TYPE size,
                                        PORT_DIRECTION_TYPE direction,
                                        SYSTEM_TIME_TYPE period,
                                        SAMPLING_PORT_ID_TYPE *id) {
  return call(SAMPLING_CREATE,
              (struct arm_sampling_request){.id = (uint32_t)id,
                                            .address = (uint32_t)name,
                                            .length = size,
                                            .direction = direction,
                                            .refresh = period});
}

static RETURN_CODE_TYPE sampling_write(SAMPLING_PORT_ID_TYPE id,
                                       MESSAGE_ADDR_TYPE data,
                                       MESSAGE_SIZE_TYPE length) {
  return call(SAMPLING_WRITE,
              (struct arm_sampling_request){
                  .id = id, .address = (uint32_t)data, .length = length});
}

static RETURN_CODE_TYPE sampling_read(SAMPLING_PORT_ID_TYPE id,
                                      MESSAGE_ADDR_TYPE data,
                                      MESSAGE_SIZE_TYPE *length,
                                      VALIDITY_TYPE *valid) {
  uint32_t validity;
  RETURN_CODE_TYPE rc =
      call(SAMPLING_READ,
           (struct arm_sampling_request){.id = id,
                                         .address = (uint32_t)data,
                                         .length = (uint32_t)length,
                                         .validity = (uint32_t)&validity});
  if (rc == NO_ERROR || rc == NO_ACTION)
    *valid = (VALIDITY_TYPE)validity;
  return rc;
}

static RETURN_CODE_TYPE sampling_id(char *name, SAMPLING_PORT_ID_TYPE *id) {
  return call(SAMPLING_ID, (struct arm_sampling_request){
                               .id = (uint32_t)id, .address = (uint32_t)name});
}

static RETURN_CODE_TYPE sampling_status(SAMPLING_PORT_ID_TYPE id,
                                        SAMPLING_PORT_STATUS_TYPE *status) {
  struct arm_sampling_status out;
  RETURN_CODE_TYPE rc =
      call(SAMPLING_STATUS,
           (struct arm_sampling_request){.id = id, .address = (uint32_t)&out});
  if (rc == NO_ERROR)
    *status = (SAMPLING_PORT_STATUS_TYPE){.REFRESH_PERIOD = out.refresh,
                                          .MAX_MESSAGE_SIZE = out.size,
                                          .PORT_DIRECTION = out.direction,
                                          .LAST_MSG_VALIDITY = out.valid};
  return rc;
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

static RETURN_CODE_TYPE sampling_create(char *name, MESSAGE_SIZE_TYPE size,
                                        PORT_DIRECTION_TYPE direction,
                                        SYSTEM_TIME_TYPE period,
                                        SAMPLING_PORT_ID_TYPE *id) {
  pok_partition_mode_t mode;
  if (pok_current_partition_get_operating_mode(&mode) != POK_ERRNO_OK ||
      mode == POK_PARTITION_MODE_NORMAL)
    return INVALID_MODE;
  if (size <= 0 || period <= 0)
    return INVALID_CONFIG;

  pok_port_direction_t core_direction;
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

  pok_port_id_t core_id;
  const uint32_t config[] = {size, core_direction, (uint32_t)period,
                             (uint64_t)period >> 32};
  const pok_ret_t ret =
      pok_syscall3(POK_SYSCALL_APEX_SAMPLING_CREATE, (uint32_t)name,
                   (uint32_t)config, (uint32_t)&core_id);
  if (ret == POK_ERRNO_OK || ret == POK_ERRNO_EXISTS)
    *id = core_id;
  return ret == POK_ERRNO_EXISTS ? NO_ACTION
         : ret == POK_ERRNO_OK   ? NO_ERROR
                                 : INVALID_CONFIG;
}

static RETURN_CODE_TYPE sampling_write(SAMPLING_PORT_ID_TYPE id,
                                       MESSAGE_ADDR_TYPE data,
                                       MESSAGE_SIZE_TYPE length) {
  if (id < 0 || length <= 0)
    return INVALID_PARAM;
  const pok_ret_t ret =
      pok_syscall3(POK_SYSCALL_APEX_SAMPLING_WRITE, id, (uint32_t)data, length);
  return ret == POK_ERRNO_SIZE ? INVALID_CONFIG : sampling_return_code(ret);
}

static RETURN_CODE_TYPE sampling_read(SAMPLING_PORT_ID_TYPE id,
                                      MESSAGE_ADDR_TYPE data,
                                      MESSAGE_SIZE_TYPE *length,
                                      VALIDITY_TYPE *valid) {
  pok_port_size_t core_length;
  bool_t core_valid;
  const pok_ret_t ret =
      pok_syscall4(POK_SYSCALL_APEX_SAMPLING_READ, id, (uint32_t)data,
                   (uint32_t)&core_length, (uint32_t)&core_valid);
  if (ret == POK_ERRNO_OK || ret == POK_ERRNO_EMPTY) {
    *length = core_length;
    *valid = core_valid ? VALID : INVALID;
  }
  return ret == POK_ERRNO_EMPTY ? NO_ACTION : sampling_return_code(ret);
}

static RETURN_CODE_TYPE sampling_id(char *name, SAMPLING_PORT_ID_TYPE *id) {
  pok_port_id_t core_id;
  if (pok_syscall2(POK_SYSCALL_APEX_SAMPLING_ID, (uint32_t)name,
                   (uint32_t)&core_id) != POK_ERRNO_OK)
    return INVALID_CONFIG;
  *id = core_id;
  return NO_ERROR;
}

static RETURN_CODE_TYPE sampling_status(SAMPLING_PORT_ID_TYPE id,
                                        SAMPLING_PORT_STATUS_TYPE *status) {
  pok_port_sampling_status_t out;
  const pok_ret_t ret =
      pok_syscall2(POK_SYSCALL_APEX_SAMPLING_STATUS, id, (uint32_t)&out);
  if (ret == POK_ERRNO_OK)
    *status = (SAMPLING_PORT_STATUS_TYPE){
        .REFRESH_PERIOD = out.refresh,
        .MAX_MESSAGE_SIZE = out.size,
        .PORT_DIRECTION =
            out.direction == POK_PORT_DIRECTION_OUT ? SOURCE : DESTINATION,
        .LAST_MSG_VALIDITY = out.validity ? VALID : INVALID};
  return sampling_return_code(ret);
}
#endif

void CREATE_SAMPLING_PORT(SAMPLING_PORT_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                          PORT_DIRECTION_TYPE direction,
                          SYSTEM_TIME_TYPE period, SAMPLING_PORT_ID_TYPE *id,
                          RETURN_CODE_TYPE *rc) {
  *rc = sampling_create(name, size, direction, period, id);
}

void WRITE_SAMPLING_MESSAGE(SAMPLING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                            MESSAGE_SIZE_TYPE length, RETURN_CODE_TYPE *rc) {
  *rc = sampling_write(id, data, length);
}

void READ_SAMPLING_MESSAGE(SAMPLING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                           MESSAGE_SIZE_TYPE *length, VALIDITY_TYPE *valid,
                           RETURN_CODE_TYPE *rc) {
  *rc = sampling_read(id, data, length, valid);
}

void GET_SAMPLING_PORT_ID(SAMPLING_PORT_NAME_TYPE name,
                          SAMPLING_PORT_ID_TYPE *id, RETURN_CODE_TYPE *rc) {
  *rc = sampling_id(name, id);
}

void GET_SAMPLING_PORT_STATUS(SAMPLING_PORT_ID_TYPE id,
                              SAMPLING_PORT_STATUS_TYPE *status,
                              RETURN_CODE_TYPE *rc) {
  *rc = sampling_status(id, status);
}

#endif
