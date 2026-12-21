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

/* The caller provides a board whose maximum message size is four bytes. */
static inline bool_t apex_blackboard_short_message(BLACKBOARD_ID_TYPE id) {
  APEX_BYTE input[5] = {1, 2, 3, 4, 5};
  APEX_BYTE output[4] = {0, 0, 91, 92};
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length = -1;

  DISPLAY_BLACKBOARD(id, input, 2, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  const MESSAGE_SIZE_TYPE invalid_sizes[] = {0, -1, 5};
  for (unsigned i = 0; i < sizeof(invalid_sizes) / sizeof(invalid_sizes[0]);
       ++i) {
    DISPLAY_BLACKBOARD(id, input, invalid_sizes[i], &rc);
    if (rc != INVALID_PARAM)
      return FALSE;
  }
  READ_BLACKBOARD(id, 0x7fffffffffffffffLL, output, &length, &rc);
  if (rc != INVALID_PARAM || length != -1 || output[0] != 0 || output[1] != 0 ||
      output[2] != 91 || output[3] != 92)
    return FALSE;
  READ_BLACKBOARD(id, 0, output, &length, &rc);
  return rc == NO_ERROR && length == 2 && output[0] == 1 && output[1] == 2 &&
         output[2] == 91 && output[3] == 92;
}

static inline bool_t
apex_blackboard_check_ineligible_reader(BLACKBOARD_ID_TYPE id) {
  APEX_BYTE value = 99;
  APEX_BYTE input = 42;
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;

  READ_BLACKBOARD(id, 0, &value, &length, &rc);
  if (rc != NOT_AVAILABLE || length != 0 || value != 99)
    return FALSE;
  length = -1;
  READ_BLACKBOARD(id, 1000000, &value, &length, &rc);
  if (rc != INVALID_MODE || length != 0 || value != 99)
    return FALSE;
  DISPLAY_BLACKBOARD(id, &input, 1, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  READ_BLACKBOARD(id, 1000000, &value, &length, &rc);
  return rc == NO_ERROR && length == 1 && value == input;
}

/* The caller has already verified that one reader is queued. */
static inline bool_t
apex_blackboard_check_empty_overflow(BLACKBOARD_ID_TYPE id) {
  APEX_BYTE value = 99;
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  READ_BLACKBOARD(id, 0x7fffffffffffffffLL, &value, &length, &rc);
  if (rc != INVALID_PARAM || length != -1 || value != 99)
    return FALSE;

  BLACKBOARD_STATUS_TYPE status;
  GET_BLACKBOARD_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.EMPTY_INDICATOR == EMPTY &&
         status.WAITING_PROCESSES == 1;
}

static inline bool_t apex_blackboard_poll_is_empty(BLACKBOARD_ID_TYPE id) {
  APEX_BYTE value = 99;
  MESSAGE_SIZE_TYPE length = -1;
  RETURN_CODE_TYPE rc;
  READ_BLACKBOARD(id, 0, &value, &length, &rc);
  return rc == NOT_AVAILABLE && length == 0 && value == 99;
}

#endif
