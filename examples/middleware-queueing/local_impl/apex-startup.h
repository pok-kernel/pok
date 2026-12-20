#include <arinc653/partition.h>
#include <arinc653/process.h>

static PROCESS_ID_TYPE start_framed_worker(void (*entry)(void), const char *name,
                                PRIORITY_TYPE priority) {
  PROCESS_ATTRIBUTE_TYPE attr = {
      .ENTRY_POINT = entry,
      .BASE_PRIORITY = priority,
      .PERIOD = INFINITE_TIME_VALUE,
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
