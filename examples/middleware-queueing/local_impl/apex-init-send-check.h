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

#ifndef POK_APEX_INIT_SEND_CHECK_H
#define POK_APEX_INIT_SEND_CHECK_H

#include <arinc653/queueing.h>

/* The caller has just created an empty, two-slot source in initialization. */
static inline bool_t apex_init_send_check(QUEUING_PORT_ID_TYPE id) {
  APEX_BYTE first[2] = {23, 24};
  APEX_BYTE second[2] = {42, 43};
  RETURN_CODE_TYPE rc;
  SEND_QUEUING_MESSAGE(id, first, sizeof(first), 10000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  SEND_QUEUING_MESSAGE(id, second, sizeof(second), 10000000, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  SEND_QUEUING_MESSAGE(id, first, sizeof(first), 10000000, &rc);
  if (rc != INVALID_MODE)
    return FALSE;
  QUEUING_PORT_STATUS_TYPE status;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.NB_MESSAGE == 2 &&
         status.WAITING_PROCESSES == 0;
}

#endif
