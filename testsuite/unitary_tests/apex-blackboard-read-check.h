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

#ifndef POK_APEX_BLACKBOARD_READ_CHECK_H
#define POK_APEX_BLACKBOARD_READ_CHECK_H

#include <arinc653/blackboard.h>
#include <types.h>

static inline bool_t apex_blackboard_read_matches(BLACKBOARD_ID_TYPE board,
                                                  SYSTEM_TIME_TYPE timeout,
                                                  uint32_t expected) {
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = 0;
  uint32_t value = 0;
  READ_BLACKBOARD(board, timeout, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  return rc == NO_ERROR && length == sizeof(value) && value == expected;
}

#endif
