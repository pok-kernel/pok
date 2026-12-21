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

#ifndef POK_APEX_BUFFER_WOULD_BLOCK_CHECK_H
#define POK_APEX_BUFFER_WOULD_BLOCK_CHECK_H

#include <arinc653/buffer.h>

static bool_t check_buffer_would_block(BUFFER_ID_TYPE id) {
  APEX_BYTE first[] = {42}, second[] = {43}, out[] = {99};
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  const SYSTEM_TIME_TYPE timeout = 1000000;

  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0 || out[0] != 99)
    return FALSE;
  length = -1;
  RECEIVE_BUFFER(id, timeout, out, &length, &rc);
  if (rc != INVALID_MODE || length != 0 || out[0] != 99)
    return FALSE;

  SEND_BUFFER(id, first, sizeof(first), timeout, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  SEND_BUFFER(id, second, sizeof(second), 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  SEND_BUFFER(id, second, sizeof(second), timeout, &rc);
  if (rc != INVALID_MODE)
    return FALSE;

  RECEIVE_BUFFER(id, timeout, out, &length, &rc);
  if (rc != NO_ERROR || length != sizeof(first) || out[0] != first[0])
    return FALSE;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  return rc == NOT_AVAILABLE && length == 0;
}

#endif
