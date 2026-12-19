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

#ifndef POK_EXAMPLES_APEX_WORKER_CHECK_H
#define POK_EXAMPLES_APEX_WORKER_CHECK_H

#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <libc/stdio.h>

static inline int apex_run_worker(void (*entry)(void)) {
  PROCESS_ATTRIBUTE_TYPE attr = {
#ifdef POK_SMALL_PERIODIC_TEST
      .PERIOD = 4000000,
      .TIME_CAPACITY = 2000000,
#else
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
#endif
      .ENTRY_POINT = (SYSTEM_ADDRESS_TYPE)entry,
      .STACK_SIZE = 4096,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .NAME = "worker",
  };
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, &id, &rc);
  if (rc != NO_ERROR) {
    printf("CREATE_PROCESS failed: %d\n", rc);
    return 1;
  }
  START(id, &rc);
  if (rc != NO_ERROR) {
    printf("START failed: %d\n", rc);
    return 1;
  }
  SET_PARTITION_MODE(NORMAL, &rc);
  printf("SET_PARTITION_MODE returned unexpectedly: %d\n", rc);
  return 1;
}

#endif
