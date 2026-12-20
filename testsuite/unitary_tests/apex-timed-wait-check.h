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

#ifndef POK_APEX_TIMED_WAIT_CHECK_H
#define POK_APEX_TIMED_WAIT_CHECK_H

#include <arinc653/time.h>
#include <types.h>

static inline bool_t apex_timed_wait_checks(void) {
  SYSTEM_TIME_TYPE before, after;
  RETURN_CODE_TYPE rc;
#ifndef POK_SMALL_PERIODIC_TEST
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_MODE)
    return FALSE;
#endif
  TIMED_WAIT(-1, &rc);
  if (rc != INVALID_PARAM)
    return FALSE;
  TIMED_WAIT(0x100000000LL * 1000, &rc);
  if (rc != INVALID_PARAM)
    return FALSE;
  GET_TIME(&before, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  TIMED_WAIT(2000001, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_TIME(&after, &rc);
  return rc == NO_ERROR && after - before >= 2000001;
}
static inline bool_t apex_periodic_release_checks(void) {
  SYSTEM_TIME_TYPE before, after;
  RETURN_CODE_TYPE rc;
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_TIME(&before, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  PERIODIC_WAIT(&rc);
  if (rc != NO_ERROR)
    return FALSE;
  GET_TIME(&after, &rc);
  return rc == NO_ERROR && after - before >= 4000000;
}
#endif
