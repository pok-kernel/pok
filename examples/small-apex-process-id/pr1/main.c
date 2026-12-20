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
#include <core/syscall.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE worker_id;

static void worker(void) {
  PROCESS_ID_TYPE found = -1;
  RETURN_CODE_TYPE rc;
  GET_MY_ID(&found, &rc);
  if (rc != NO_ERROR || found != worker_id)
    return;
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(found, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != RUNNING)
    return;
  uint32_t untouched = 42;
  if (pok_syscall2(POK_SYSCALL_THREAD_ID, (uint32_t)&untouched, 1) !=
          POK_ERRNO_EINVAL ||
      untouched != 42 ||
      pok_syscall2(POK_SYSCALL_THREAD_ID, (uint32_t)&worker, 0) !=
          POK_ERRNO_EINVAL)
    return;
  printf("[apex-process] Worker identity and RUNNING status verified\n");
  pok_shutdown();
}

int main(void) {
  PROCESS_ID_TYPE found = -1;
  RETURN_CODE_TYPE rc;
  GET_MY_ID(&found, &rc);
  if (rc != INVALID_MODE || found != -1)
    return 1;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = worker,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = "identity",
  };
  CREATE_PROCESS(&attr, &worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
