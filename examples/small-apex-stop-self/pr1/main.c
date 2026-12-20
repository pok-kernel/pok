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

static PROCESS_ID_TYPE stopped_id;
static volatile bool_t entered, returned;

static void stop_worker(void) {
  if (pok_syscall2(POK_SYSCALL_THREAD_STOPSELF, 1, 0) != POK_ERRNO_EINVAL)
    return;
  entered = TRUE;
  STOP_SELF();
  returned = TRUE;
}

static void observer(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PROCESS_STATUS(stopped_id, &status, &rc);
  if (!entered || returned || rc != NO_ERROR || status.PROCESS_STATE != DORMANT)
    return;
  printf("[apex-process] STOP_SELF became DORMANT without returning\n");
  pok_shutdown();
}

static bool_t start(void (*entry)(void), char name, PRIORITY_TYPE priority,
                    PROCESS_ID_TYPE *id) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = entry,
      .BASE_PRIORITY = priority,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = {name, 0},
  };
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  START(*id, &rc);
  return rc == NO_ERROR;
}

int main(void) {
  if (pok_syscall2(POK_SYSCALL_THREAD_STOPSELF, 0, 0) != POK_ERRNO_EPERM)
    return 1;
  PROCESS_ID_TYPE observer_id;
  if (!start(stop_worker, 's', 42, &stopped_id) ||
      !start(observer, 'o', 40, &observer_id))
    return 1;
  RETURN_CODE_TYPE rc;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
