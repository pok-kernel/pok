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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_EXAMPLES_APEX_CLOCK_CHECK_H
#define POK_EXAMPLES_APEX_CLOCK_CHECK_H

#include <arinc653/time.h>
#include <core/time.h>

/* The public sample must lie between native reads of the same clock. */
static inline bool_t apex_clock_matches_native(pok_time_t before) {
  SYSTEM_TIME_TYPE apex_now;
  RETURN_CODE_TYPE rc;
  pok_time_t after;
  GET_TIME(&apex_now, &rc);
  return rc == NO_ERROR && apex_now >= 0 &&
         pok_time_gettick(&after) == POK_ERRNO_OK &&
         (pok_time_t)apex_now >= before && (pok_time_t)apex_now <= after;
}

#endif
