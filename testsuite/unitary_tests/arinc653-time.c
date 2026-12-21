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
static pok_ret_t sleep_result = POK_ERRNO_OK;
static pok_ret_t period_result = POK_ERRNO_OK;

pok_ret_t pok_thread_sleep_apex(pok_time_t ns) {
  ++sleeps;
  last_delay = ns;
  return sleep_result;
}

pok_ret_t pok_thread_period_apex(void) { return period_result; }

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
  if (rc != NO_ERROR || sleeps != 2 || last_delay != 2000)
    return 2;
  TIMED_WAIT(1, &rc);
  if (rc != NO_ERROR || sleeps != 3 || last_delay != 1)
    return 3;
  TIMED_WAIT(2001, &rc);
  if (rc != NO_ERROR || sleeps != 4 || last_delay != 2001)
    return 4;
  TIMED_WAIT(INFINITE_TIME_VALUE, &rc);
  if (rc != INVALID_PARAM || sleeps != 4)
    return 5;
  TIMED_WAIT(0xffffffffLL * 1000, &rc);
  if (rc != NO_ERROR || sleeps != 5 || last_delay != 0xffffffffULL * 1000)
    return 6;
  TIMED_WAIT(0xffffffffLL * 1000 + 1, &rc);
  if (rc != NO_ERROR || sleeps != 6 || last_delay != 0xffffffffULL * 1000 + 1)
    return 7;
  sleep_result = POK_ERRNO_MODE;
  TIMED_WAIT(0, &rc);
  if (rc != INVALID_MODE || sleeps != 7)
    return 8;
  sleep_result = POK_ERRNO_EINVAL;
  TIMED_WAIT(1000, &rc);
  if (rc != INVALID_PARAM || sleeps != 8)
    return 10;
  period_result = POK_ERRNO_EINVAL;
  PERIODIC_WAIT(&rc);
  if (rc != INVALID_CONFIG)
    return 9;
  return 0;
}
