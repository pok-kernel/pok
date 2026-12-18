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

#include <arinc653/time.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static void check_wait(void) {
  RETURN_CODE_TYPE rc;
  SYSTEM_TIME_TYPE before, after;
  const SYSTEM_TIME_TYPE delay = 20000001;

  GET_TIME(&before, &rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] Initial GET_TIME failed: %d\n", rc);
    pok_shutdown();
  }
  TIMED_WAIT(delay, &rc);
  if (rc != NO_ERROR) {
    printf("[apex-time] TIMED_WAIT failed: %d\n", rc);
    pok_shutdown();
  }
  GET_TIME(&after, &rc);
  if (rc != NO_ERROR || after - before < delay) {
    printf("[apex-time] TIMED_WAIT returned before the requested delay\n");
    pok_shutdown();
  }
  printf("[apex-time] APEX timed wait completed\n");
  pok_shutdown();
}

int main(void) {
  uint32_t thread;
  pok_thread_attr_t attr = {
      .priority = 10, .entry = check_wait, .period = INFINITE_TIME_VALUE};
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-time] Thread creation failed\n");
    pok_shutdown();
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
