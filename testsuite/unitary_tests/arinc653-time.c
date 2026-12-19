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

#include <arinc653/time.h>
#include <core/thread.h>
#include <core/time.h>

static unsigned int sleeps;
static pok_time_t last_delay;

pok_ret_t pok_thread_sleep(pok_time_t us) {
  ++sleeps;
  last_delay = us;
  return POK_ERRNO_OK;
}

pok_ret_t pok_thread_period_apex(void) { return POK_ERRNO_OK; }

pok_ret_t pok_time_get(pok_time_t *ns) {
  *ns = 0;
  return POK_ERRNO_OK;
}

int main(void) {
  RETURN_CODE_TYPE rc;
  TIMED_WAIT(0, &rc);
  if (rc != NO_ERROR || sleeps != 1 || last_delay != 0)
    return 1;
  TIMED_WAIT(2000, &rc);
  if (rc != NO_ERROR || sleeps != 2 || last_delay != 2)
    return 2;
  TIMED_WAIT(1, &rc);
  if (rc != NO_ERROR || sleeps != 3 || last_delay != 1)
    return 3;
  TIMED_WAIT(2001, &rc);
  if (rc != NO_ERROR || sleeps != 4 || last_delay != 3)
    return 4;
  TIMED_WAIT(INFINITE_TIME_VALUE, &rc);
  if (rc != INVALID_PARAM || sleeps != 4)
    return 5;
  TIMED_WAIT(0xffffffffLL * 1000, &rc);
  if (rc != NO_ERROR || sleeps != 5 || last_delay != 0xffffffffULL)
    return 6;
  TIMED_WAIT(0xffffffffLL * 1000 + 1, &rc);
  if (rc != INVALID_PARAM || sleeps != 5)
    return 7;
  return 0;
}
