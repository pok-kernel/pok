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

#ifndef POK_APEX_QUEUE_HANDLER_RECEIVE_CHECK_H
#define POK_APEX_QUEUE_HANDLER_RECEIVE_CHECK_H

#include <arinc653/queueing.h>

/* A two-byte frame (42, 43) is queued for the handler, with no waiter. */
static inline bool_t apex_queue_handler_receive_check(QUEUING_PORT_ID_TYPE id) {
  APEX_BYTE payload[4] = {0, 0, 91, 92};
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  RECEIVE_QUEUING_MESSAGE(id, 1000000, payload, &length, &rc);
  if (rc != NO_ERROR || length != 2 || payload[0] != 42 || payload[1] != 43 ||
      payload[2] != 91 || payload[3] != 92)
    return FALSE;
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 0, payload, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0)
    return FALSE;
  length = -1;
  RECEIVE_QUEUING_MESSAGE(id, 1000000, payload, &length, &rc);
  return rc == INVALID_MODE && length == 0;
}

#endif
