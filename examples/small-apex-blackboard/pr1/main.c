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
  CREATE_BLACKBOARD(name, 4, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_BLACKBOARD(name, 4, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  APEX_BYTE first[4] = {1, 2, 3, 4};
  APEX_BYTE latest[2] = {5, 6};
  APEX_BYTE out[4] = {0};
  MESSAGE_SIZE_TYPE length;
  READ_BLACKBOARD(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  DISPLAY_BLACKBOARD(id, first, sizeof(first), &rc);
  if (rc != NO_ERROR)
    return 1;
  DISPLAY_BLACKBOARD(id, latest, sizeof(latest), &rc);
  if (rc != NO_ERROR)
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
  if (rc != NOT_AVAILABLE)
    return 1;
  printf("[blackboard] single-thread polling verified\n");
  pok_shutdown();
  return 0;
}
