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
#include <libc/stdio.h>

static void request_idle(void) {
  RETURN_CODE_TYPE rc;
  printf("[apex-idle] Requesting IDLE\n");
  SET_PARTITION_MODE(IDLE, &rc);
  printf("[apex-idle] FAILED: IDLE returned %d\n", rc);
  for (;;)
    ;
}

#ifdef POK_APEX_IDLE_WORKER_PROBE
#include "../../../../examples/apex-worker-check.h"

static void worker(void) {
  PARTITION_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&status, &rc);
  if (rc != NO_ERROR || status.OPERATING_MODE != NORMAL) {
    printf("[apex-idle] FAILED: worker not in NORMAL\n");
    for (;;)
      ;
  }
  request_idle();
}

int main(void) { return apex_run_worker(worker); }
#else
int main(void) {
  request_idle();
  return 1;
}
#endif
