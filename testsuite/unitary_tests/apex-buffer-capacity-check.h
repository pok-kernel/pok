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
 *                                      Copyright (c) 2007-2026 POK team
 */

#ifndef POK_APEX_BUFFER_CAPACITY_CHECK_H
#define POK_APEX_BUFFER_CAPACITY_CHECK_H

#include <arinc653/buffer.h>

static bool_t check_apex_buffer_nonpositive_lengths(BUFFER_ID_TYPE id,
                                                    MESSAGE_RANGE_TYPE count) {
  APEX_BYTE payload = 0xff;
  const MESSAGE_SIZE_TYPE rejected[] = {0, -1};
  for (unsigned int i = 0; i < sizeof(rejected) / sizeof(rejected[0]); ++i) {
    RETURN_CODE_TYPE rc;
    BUFFER_STATUS_TYPE status;
    SEND_BUFFER(id, &payload, rejected[i], 0, &rc);
    if (rc != INVALID_PARAM)
      return FALSE;
    GET_BUFFER_STATUS(id, &status, &rc);
    if (rc != NO_ERROR || status.NB_MESSAGE != count ||
        status.WAITING_PROCESSES != 0)
      return FALSE;
  }
  return TRUE;
}

static bool_t check_apex_buffer_capacity(void) {
  BUFFER_NAME_TYPE name = "wide";
  BUFFER_ID_TYPE id;
  BUFFER_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  const MESSAGE_RANGE_TYPE limit = SYSTEM_LIMIT_NUMBER_OF_MESSAGES;
  CREATE_BUFFER(name, 1, limit, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_BUFFER_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.MAX_NB_MESSAGE != limit ||
      status.NB_MESSAGE != 0 || !check_apex_buffer_nonpositive_lengths(id, 0))
    return FALSE;

  for (MESSAGE_RANGE_TYPE i = 0; i < limit; ++i) {
    APEX_BYTE value = (APEX_BYTE)i;
    SEND_BUFFER(id, &value, 1, 0, &rc);
    if (rc != NO_ERROR)
      return FALSE;
  }
  GET_BUFFER_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.MAX_NB_MESSAGE != limit ||
      status.NB_MESSAGE != limit ||
      !check_apex_buffer_nonpositive_lengths(id, limit))
    return FALSE;
  APEX_BYTE value = 0;
  SEND_BUFFER(id, &value, 1, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;

  for (MESSAGE_RANGE_TYPE i = 0; i < limit; ++i) {
    MESSAGE_SIZE_TYPE length;
    RECEIVE_BUFFER(id, 0, &value, &length, &rc);
    if (rc != NO_ERROR || length != 1 || value != (APEX_BYTE)i)
      return FALSE;
  }
  GET_BUFFER_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.NB_MESSAGE == 0 &&
         status.MAX_NB_MESSAGE == limit;
}

#endif
