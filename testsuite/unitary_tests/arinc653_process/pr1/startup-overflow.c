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

#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static void must_not_run(void) {
  printf("[apex-start-overflow] Unexpected process dispatch\n");
  for (;;)
    ;
}

int main(void) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = must_not_run,
      .BASE_PRIORITY = 10,
#ifdef POK_APEX_PERIODIC_START_OVERFLOW
      /* Largest common multiple of the 80 ms and 200 ms major frames. */
      .PERIOD = 9223372036800000000LL,
      .TIME_CAPACITY = 9223372036800000000LL,
#else
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = 0x7fffffffffffffffLL,
#endif
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "overflow",
  };
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  PARTITION_STATUS_TYPE before, after;
  GET_PARTITION_STATUS(&before, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_PROCESS(&attr, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
#ifdef POK_APEX_PERIODIC_START_OVERFLOW
  /* The first marked window is 20 ms in these deployments. */
  DELAYED_START(id, 40000000, &rc);
#else
  DELAYED_START(id, 1000000, &rc);
#endif
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  if (rc != INVALID_MODE)
    return 1;
  GET_PARTITION_STATUS(&after, &rc);
  if (rc != NO_ERROR || after.OPERATING_MODE != before.OPERATING_MODE)
    return 1;
  printf("[apex-start-overflow] Guest remained in initialization\n");
#if defined(__sparc__) || defined(__powerpc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
  return 1;
}
