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

#ifndef POK_APEX_QUEUE_HANDLER_SEND_CHECK_H
#define POK_APEX_QUEUE_HANDLER_SEND_CHECK_H

#include <arinc653/queueing.h>

/* The caller is the error handler and owns an empty two-slot source. */
static inline const char *
apex_queue_handler_send_check(QUEUING_PORT_ID_TYPE id) {
  RETURN_CODE_TYPE rc;
  APEX_BYTE frame = 42;
  SEND_QUEUING_MESSAGE(id, &frame, sizeof(frame), 10000000, &rc);
  if (rc != NO_ERROR)
    return "error handler can send with a free slot";
  frame = 43;
  SEND_QUEUING_MESSAGE(id, &frame, sizeof(frame), 10000000, &rc);
  if (rc != NO_ERROR)
    return "error handler can send into the last slot";
  frame = 44;
  SEND_QUEUING_MESSAGE(id, &frame, sizeof(frame), 0, &rc);
  if (rc != NOT_AVAILABLE)
    return "error handler can poll a full source";
  SEND_QUEUING_MESSAGE(id, &frame, sizeof(frame), 10000000, &rc);
  if (rc != INVALID_MODE)
    return "error handler cannot block on framed send";
  QUEUING_PORT_STATUS_TYPE status;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.NB_MESSAGE != 2 || status.WAITING_PROCESSES != 0)
    return "rejected handler sends did not change queue occupancy or waiters";

  return 0;
}

#endif
