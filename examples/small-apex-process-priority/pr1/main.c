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
#include <arinc653/time.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE worker_id, dormant_id, later_id;
static volatile unsigned order;

static void first(void) {
  order = order * 10 + 1;
  STOP_SELF();
}

static void later(void) {
  order = order * 10 + 2;
  STOP_SELF();
}

static void worker(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_STATUS_TYPE status;
  SET_PRIORITY(-1, 23, &rc);
  if (rc != INVALID_PARAM)
    return;
  SET_PRIORITY(worker_id, MAX_PRIORITY_VALUE + 1, &rc);
  if (rc != INVALID_PARAM)
    return;
  SET_PRIORITY(dormant_id, 23, &rc);
  if (rc != INVALID_MODE)
    return;
  SET_PRIORITY(worker_id, 23, &rc);
  if (rc != NO_ERROR)
    return;
  GET_PROCESS_STATUS(worker_id, &status, &rc);
  if (rc != NO_ERROR || status.PROCESS_STATE != RUNNING ||
      status.CURRENT_PRIORITY != 23 || status.ATTRIBUTES.BASE_PRIORITY != 10)
    return;
  START(dormant_id, &rc);
  if (rc != NO_ERROR)
    return;
  START(later_id, &rc);
  if (rc != NO_ERROR)
    return;
  SET_PRIORITY(dormant_id, 10, &rc);
  if (rc != NO_ERROR || order != 0)
    return;
  TIMED_WAIT(1000000, &rc);
  if (rc != NO_ERROR || order != 21)
    return;
  printf("[apex-process] SET_PRIORITY changed current but not base priority\n");
  pok_shutdown();
}

int main(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = worker,
      .BASE_PRIORITY = 10,
      .DEADLINE = SOFT,
      .STACK_SIZE = 2048,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .NAME = "priority",
  };
  CREATE_PROCESS(&attr, &worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  START(worker_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = first;
  attr.NAME[0] = 'd';
  CREATE_PROCESS(&attr, &dormant_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  attr.ENTRY_POINT = later;
  attr.NAME[0] = 'l';
  CREATE_PROCESS(&attr, &later_id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SET_PARTITION_MODE(NORMAL, &rc);
  return 1;
}
