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
  if (rc != NO_ERROR || status.PROCESS_STATE != RUNNING ||
      status.ATTRIBUTES.PERIOD != INFINITE_TIME_VALUE ||
      status.ATTRIBUTES.TIME_CAPACITY != INFINITE_TIME_VALUE ||
      status.DEADLINE_TIME != INFINITE_TIME_VALUE)
    return;
  if (status.ATTRIBUTES.ENTRY_POINT != worker)
    return;
  GET_PROCESS_STATUS(-1, &status, &rc);
  if (rc != INVALID_PARAM || status.PROCESS_STATE != RUNNING ||
      status.ATTRIBUTES.ENTRY_POINT != worker ||
      status.DEADLINE_TIME != INFINITE_TIME_VALUE)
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
      .PERIOD = -2,
      .TIME_CAPACITY = -3,
      .NAME = "identity",
  };
  GET_PROCESS_ID(&attr.NAME, &found, &rc);
  if (rc != INVALID_CONFIG || found != -1)
    return 1;
  PROCESS_ATTRIBUTE_TYPE bad = attr;
  bad.PERIOD = 0;
  bad.TIME_CAPACITY = 0;
  PROCESS_ID_TYPE rejected = -1;
  CREATE_PROCESS(&bad, &rejected, &rc);
  if (rc != INVALID_PARAM || rejected != -1)
    return 1;
  CREATE_PROCESS(&attr, &worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  PROCESS_NAME_TYPE missing = "missing";
  GET_PROCESS_ID(&missing, &found, &rc);
  if (rc != INVALID_CONFIG || found != -1)
    return 1;
  GET_PROCESS_ID(&attr.NAME, &found, &rc);
  if (rc != NO_ERROR || found != worker_id)
    return 1;
  START(worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
