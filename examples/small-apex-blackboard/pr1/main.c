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

#include <arinc653/blackboard.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_blackboards_names[] = {"test"};

int main(void) {
  BLACKBOARD_NAME_TYPE name = "test";
  BLACKBOARD_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  BLACKBOARD_ID_TYPE found;
  BLACKBOARD_STATUS_TYPE status;
  GET_BLACKBOARD_ID(name, &found, &rc);
  if (rc != INVALID_CONFIG)
    return 1;
  CREATE_BLACKBOARD(name, 4, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_BLACKBOARD(name, 4, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  GET_BLACKBOARD_ID(name, &found, &rc);
  if (rc != NO_ERROR || found != id)
    return 1;
  GET_BLACKBOARD_STATUS(id + 256, &status, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.EMPTY_INDICATOR != EMPTY ||
      status.MAX_MESSAGE_SIZE != 4 || status.WAITING_PROCESSES != 0)
    return 1;
  APEX_BYTE first[4] = {1, 2, 3, 4};
  APEX_BYTE latest[2] = {5, 6};
  APEX_BYTE out[4] = {0};
  MESSAGE_SIZE_TYPE length = -1;
  READ_BLACKBOARD(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0)
    return 1;
  DISPLAY_BLACKBOARD(id + 256, first, sizeof(first), &rc);
  if (rc != INVALID_PARAM)
    return 1;
  READ_BLACKBOARD(id + 256, 0, out, &length, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CLEAR_BLACKBOARD(id + 256, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  DISPLAY_BLACKBOARD(id, first, sizeof(first), &rc);
  if (rc != NO_ERROR)
    return 1;
  DISPLAY_BLACKBOARD(id, latest, sizeof(latest), &rc);
  if (rc != NO_ERROR)
    return 1;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.EMPTY_INDICATOR != OCCUPIED ||
      status.MAX_MESSAGE_SIZE != 4 || status.WAITING_PROCESSES != 0)
    return 1;
  for (unsigned i = 0; i < 2; ++i) {
    READ_BLACKBOARD(id, 0, out, &length, &rc);
    if (rc != NO_ERROR || length != sizeof(latest) || out[0] != 5 ||
        out[1] != 6)
      return 1;
  }
  CLEAR_BLACKBOARD(id, &rc);
  if (rc != NO_ERROR)
    return 1;
  READ_BLACKBOARD(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0)
    return 1;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.EMPTY_INDICATOR != EMPTY)
    return 1;
  printf("[blackboard] single-thread polling verified\n");
  pok_shutdown();
  return 0;
}
