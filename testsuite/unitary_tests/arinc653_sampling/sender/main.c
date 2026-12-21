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
 *                                      Copyright (c) 2007-2025 POK team
 */

#include <arinc653/sampling.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#ifdef POK_APEX_SAMPLING_EXPIRY_PROBE
#include <core/time.h>
#endif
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

static SAMPLING_PORT_ID_TYPE id;

static void exchange(void) {
  RETURN_CODE_TYPE rc;
  APEX_BYTE payload[2] = {0x42, 0x17};
  APEX_BYTE invalid_read[4];
  MESSAGE_SIZE_TYPE length;
  VALIDITY_TYPE validity;
  READ_SAMPLING_MESSAGE(id, invalid_read, &length, &validity, &rc);
  if (rc != INVALID_MODE) {
    printf("Unexpected return code reading a source port: %d\n", rc);
    finish();
  }
  APEX_BYTE oversized[260] = {0x5a};
  WRITE_SAMPLING_MESSAGE(id, payload, sizeof(payload), &rc);
  if (rc != NO_ERROR) {
    printf("Unexpected initial sampling write result: %d\n", rc);
    finish();
  }
  WRITE_SAMPLING_MESSAGE(id, oversized, sizeof(oversized), &rc);
  if (rc != INVALID_CONFIG) {
    printf("Unexpected oversized sampling write result: %d\n", rc);
    finish();
  }
  WRITE_SAMPLING_MESSAGE(id, oversized, 0, &rc);
  if (rc != INVALID_PARAM) {
    printf("Unexpected zero-length sampling write result: %d\n", rc);
    finish();
  }
  for (;;) {
#ifdef POK_APEX_SAMPLING_EXPIRY_PROBE
    pok_time_t now;
    if (pok_time_gettick(&now) != POK_ERRNO_OK) {
      printf("Unexpected sampling clock result\n");
      finish();
    }
    if (now >= 500000000)
      for (;;)
        ;
#endif
    WRITE_SAMPLING_MESSAGE(id, payload, sizeof(payload), &rc);
    if (rc != NO_ERROR) {
      printf("write %d\n", rc);
      finish();
    }
  }
}

int main(void) {
  RETURN_CODE_TYPE rc;
  uint32_t thread;
  pok_thread_attr_t attr = {.priority = 10, .entry = exchange};
  SAMPLING_PORT_NAME_TYPE name = "dataout";
  CREATE_SAMPLING_PORT(name, 4, SOURCE, 5000000000LL, &id, &rc);
  if (rc != NO_ERROR) {
    printf("Port creation failed: %d\n", rc);
    finish();
  }
  SAMPLING_PORT_STATUS_TYPE status;
  GET_SAMPLING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.PORT_DIRECTION != SOURCE ||
      status.LAST_MSG_VALIDITY != INVALID ||
      status.REFRESH_PERIOD != 5000000000LL || status.MAX_MESSAGE_SIZE != 4) {
    printf("Unexpected status for an empty source port\n");
    finish();
  }
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("Thread creation failed\n");
    finish();
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
