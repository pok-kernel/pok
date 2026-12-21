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

#include <arinc653/sampling-request.h>
#include <arinc653/sampling.h>
#include <arinc653/types.h>
#include <core/syscall.h>

static RETURN_CODE_TYPE call(enum apex_sampling_op op,
                             struct apex_sampling_request req) {
  return (RETURN_CODE_TYPE)pok_syscall2(POK_SYSCALL_APEX_SAMPLING, op,
                                        (uint32_t)&req);
}

static RETURN_CODE_TYPE sampling_create(char *name, MESSAGE_SIZE_TYPE size,
                                        PORT_DIRECTION_TYPE direction,
                                        SYSTEM_TIME_TYPE period,
                                        SAMPLING_PORT_ID_TYPE *id) {
  return call(SAMPLING_CREATE,
              (struct apex_sampling_request){.id = (uint32_t)id,
                                             .address = (uint32_t)name,
                                             .length = size,
                                             .direction = direction,
                                             .refresh = period});
}

static RETURN_CODE_TYPE sampling_write(SAMPLING_PORT_ID_TYPE id,
                                       MESSAGE_ADDR_TYPE data,
                                       MESSAGE_SIZE_TYPE length) {
  return call(SAMPLING_WRITE,
              (struct apex_sampling_request){
                  .id = id, .address = (uint32_t)data, .length = length});
}

static RETURN_CODE_TYPE sampling_read(SAMPLING_PORT_ID_TYPE id,
                                      MESSAGE_ADDR_TYPE data,
                                      MESSAGE_SIZE_TYPE *length,
                                      VALIDITY_TYPE *valid) {
  uint32_t validity;
  RETURN_CODE_TYPE rc =
      call(SAMPLING_READ,
           (struct apex_sampling_request){.id = id,
                                          .address = (uint32_t)data,
                                          .length = (uint32_t)length,
                                          .validity = (uint32_t)&validity});
  if (rc == NO_ERROR || rc == NO_ACTION)
    *valid = (VALIDITY_TYPE)validity;
  return rc;
}

static RETURN_CODE_TYPE sampling_id(char *name, SAMPLING_PORT_ID_TYPE *id) {
  return call(SAMPLING_ID, (struct apex_sampling_request){
                               .id = (uint32_t)id, .address = (uint32_t)name});
}

static RETURN_CODE_TYPE sampling_status(SAMPLING_PORT_ID_TYPE id,
                                        SAMPLING_PORT_STATUS_TYPE *status) {
  struct apex_sampling_status out;
  RETURN_CODE_TYPE rc =
      call(SAMPLING_STATUS,
           (struct apex_sampling_request){.id = id, .address = (uint32_t)&out});
  if (rc == NO_ERROR)
    *status = (SAMPLING_PORT_STATUS_TYPE){.REFRESH_PERIOD = out.refresh,
                                          .MAX_MESSAGE_SIZE = out.size,
                                          .PORT_DIRECTION = out.direction,
                                          .LAST_MSG_VALIDITY = out.valid};
  return rc;
}

void CREATE_SAMPLING_PORT(SAMPLING_PORT_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                          PORT_DIRECTION_TYPE direction,
                          SYSTEM_TIME_TYPE period, SAMPLING_PORT_ID_TYPE *id,
                          RETURN_CODE_TYPE *rc) {
  *rc = sampling_create(name, size, direction, period, id);
}

void WRITE_SAMPLING_MESSAGE(SAMPLING_PORT_ID_TYPE id, MESSAGE_ADDR_TYPE data,
                            MESSAGE_SIZE_TYPE length, RETURN_CODE_TYPE *rc) {
  *rc =
      id < 0 || length <= 0 ? INVALID_PARAM : sampling_write(id, data, length);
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
