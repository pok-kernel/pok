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

#include <arinc653/partition.h>
#include <arinc653/process.h>

static PROCESS_ID_TYPE
start_framed_worker_with_period(void (*entry)(void), const char *name,
                                PRIORITY_TYPE priority,
                                SYSTEM_TIME_TYPE period) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = entry,
      .BASE_PRIORITY = priority,
      .PERIOD = period,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = 2048,
      .DEADLINE = SOFT,
  };
  for (unsigned i = 0; name[i]; ++i)
    attr.NAME[i] = name[i];
  PROCESS_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_PROCESS(&attr, &id, &rc);
  smoke_check(rc == NO_ERROR, "create APEX framed worker");
  START(id, &rc);
  smoke_check(rc == NO_ERROR, "start APEX framed worker");
  return id;
}

static inline PROCESS_ID_TYPE start_framed_worker(void (*entry)(void),
                                                  const char *name,
                                                  PRIORITY_TYPE priority) {
  return start_framed_worker_with_period(entry, name, priority,
                                         INFINITE_TIME_VALUE);
}
