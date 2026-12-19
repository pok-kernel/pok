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
 *                                      Copyright (c) 2007-2025 POK team
 */

#ifdef POK_NEEDS_ARINC653_TIME

#include <arinc653/time.h>
#include <arinc653/types.h>

#include <core/thread.h>
#include <core/time.h>
#include <types.h>

unsigned long long __udivdi3(unsigned long long num, unsigned long long den);

#if !defined(POK_ARCH_ARM) || defined(POK_NEEDS_THREAD_SLEEP)
void TIMED_WAIT(SYSTEM_TIME_TYPE delay_time, RETURN_CODE_TYPE *return_code) {
  /* The sleep syscall accepts an unsigned 32-bit delay in microseconds.
   * Keep zero unchanged, but never round a positive delay down. */
  if (delay_time < 0 || delay_time > 0xffffffffLL * 1000) {
    *return_code = INVALID_PARAM;
    return;
  }
  pok_time_t delay_us = ((pok_time_t)delay_time + 999) / 1000;
  *return_code = (RETURN_CODE_TYPE)pok_thread_sleep(delay_us);
}

#endif

#if !defined(POK_ARCH_ARM) || defined(POK_NEEDS_THREAD_SLEEP)
void PERIODIC_WAIT(RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  core_ret = pok_thread_period_apex();
  if (core_ret == POK_ERRNO_MODE) {
    *return_code = INVALID_MODE;
    return;
  }
  *return_code = (RETURN_CODE_TYPE)core_ret;
}

#endif

void GET_TIME(SYSTEM_TIME_TYPE *system_time, RETURN_CODE_TYPE *return_code) {
  *return_code = pok_time_get((pok_time_t *)system_time) == POK_ERRNO_OK
                     ? NO_ERROR
                     : INVALID_PARAM;
}

#ifndef POK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE
void REPLENISH(SYSTEM_TIME_TYPE budget_time, RETURN_CODE_TYPE *return_code) {
  (void)budget_time;
  *return_code = NOT_AVAILABLE;
}
#endif

#endif
