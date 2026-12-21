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
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check_mode(OPERATING_MODE_TYPE mode, RETURN_CODE_TYPE expected) {
  RETURN_CODE_TYPE rc;
  SET_PARTITION_MODE(mode, &rc);
  if (rc != expected) {
    printf("[apex-mode] SET_PARTITION_MODE(%d): expected %d, got %d\n", mode,
           expected, rc);
    finish();
  }
}

static void check_partition_status(OPERATING_MODE_TYPE mode) {
  PARTITION_STATUS_TYPE status = {.IDENTIFIER = -1};
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&status, &rc);
  if (rc != NO_ERROR || status.IDENTIFIER != 0 ||
      status.OPERATING_MODE != mode || status.PERIOD != 5000000000LL ||
      status.DURATION != 5000000000LL || status.LOCK_LEVEL != 0 ||
      status.START_CONDITION != NORMAL_START ||
      status.NUM_ASSIGNED_CORES != 1) {
    printf("[apex-mode] Unexpected partition status: rc=%d id=%ld mode=%d\n",
           rc, status.IDENTIFIER, status.OPERATING_MODE);
    finish();
  }
}

static void check_normal_mode(void) {
  check_partition_status(NORMAL);
  check_mode(NORMAL, NO_ACTION);
  check_mode(WARM_START, INVALID_MODE);
  printf("[apex-mode] APEX partition mode transitions checked\n");
  finish();
}

int main(void) {
  uint32_t thread;
  RETURN_CODE_TYPE rc;
  pok_thread_attr_t attr = {.priority = 10,
                            .entry = check_normal_mode,
                            .period = INFINITE_TIME_VALUE};

  /* The generic kernel boots this fixture in warm initialization mode. */
  check_partition_status(WARM_START);
  check_mode(WARM_START, INVALID_MODE);
  check_partition_status(WARM_START);
  check_mode((OPERATING_MODE_TYPE)99, INVALID_PARAM);
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("[apex-mode] Thread creation failed\n");
    finish();
  }
  SET_PARTITION_MODE(NORMAL, &rc);
  printf("[apex-mode] Initial SET_PARTITION_MODE(NORMAL) returned %d\n", rc);
  finish();
  return 1;
}
