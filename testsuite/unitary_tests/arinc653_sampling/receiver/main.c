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
  SAMPLING_PORT_NAME_TYPE name = "datain";
  SAMPLING_PORT_ID_TYPE late = -1;
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, 1000000000, &late, &rc);
  if (rc != INVALID_MODE || late != -1) {
    printf("Unexpected sampling creation in NORMAL: %d\n", rc);
    finish();
  }
  APEX_BYTE payload[4] = {0};
  for (MESSAGE_SIZE_TYPE length = 0; length >= -1; --length) {
    WRITE_SAMPLING_MESSAGE(id, payload, length, &rc);
    if (rc != INVALID_PARAM) {
      printf("Unexpected nonpositive sampling write length result: %d\n", rc);
      finish();
    }
  }
  MESSAGE_SIZE_TYPE overlapping = -1;
  VALIDITY_TYPE unchanged = VALID;
  READ_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&overlapping, &overlapping,
                        &unchanged, &rc);
  if (rc != INVALID_PARAM || overlapping != -1 || unchanged != VALID) {
    printf("Unexpected result from sampling read with overlapping outputs\n");
    finish();
  }
  WRITE_SAMPLING_MESSAGE(id, payload, sizeof(payload), &rc);
  if (rc != INVALID_MODE) {
    printf("Unexpected return code writing a destination port: %d\n", rc);
    finish();
  }
  for (;;) {
    SAMPLING_PORT_STATUS_TYPE before;
    GET_SAMPLING_PORT_STATUS(id, &before, &rc);
    if (rc != NO_ERROR || before.LAST_MSG_VALIDITY != INVALID) {
      printf("Sampling validity changed before the first read\n");
      finish();
    }
    MESSAGE_SIZE_TYPE length = 0;
    VALIDITY_TYPE validity = INVALID;
    READ_SAMPLING_MESSAGE(id, payload, &length, &validity, &rc);
    if (rc == NO_ERROR && validity == VALID && length == 2 &&
        payload[0] == 0x42 && payload[1] == 0x17) {
      SAMPLING_PORT_STATUS_TYPE status;
      GET_SAMPLING_PORT_STATUS(id, &status, &rc);
      if (rc != NO_ERROR || status.PORT_DIRECTION != DESTINATION ||
          status.LAST_MSG_VALIDITY != VALID ||
          status.REFRESH_PERIOD != 1000000000 || status.MAX_MESSAGE_SIZE != 4) {
        printf("Unexpected status for a fresh destination port\n");
        finish();
      }
#ifdef POK_APEX_SAMPLING_EXPIRY_PROBE
      pok_time_t now;
      do {
        if (pok_time_gettick(&now) != POK_ERRNO_OK) {
          printf("Unexpected sampling clock result\n");
          finish();
        }
      } while (now <= 1800000000);
      GET_SAMPLING_PORT_STATUS(id, &status, &rc);
      if (rc != NO_ERROR || status.LAST_MSG_VALIDITY != VALID) {
        printf("Unexpected sampling status change before the stale read\n");
        finish();
      }
      READ_SAMPLING_MESSAGE(id, payload, &length, &validity, &rc);
      if (rc != NO_ERROR || validity != INVALID || length != 2 ||
          payload[0] != 0x42 || payload[1] != 0x17) {
        printf("Unexpected expired sampling read\n");
        finish();
      }
      GET_SAMPLING_PORT_STATUS(id, &status, &rc);
      if (rc != NO_ERROR || status.LAST_MSG_VALIDITY != INVALID) {
        printf("Unexpected sampling status after the stale read\n");
        finish();
      }
      printf(
          "[sampling-expiry] last-read validity retained until stale read\n");
#endif
      printf("Sampling payload received!\n");
      finish();
    }
  }
}

int main(void) {
  RETURN_CODE_TYPE rc;
  uint32_t thread;
  pok_thread_attr_t attr = {.priority = 10, .entry = exchange};
  SAMPLING_PORT_NAME_TYPE name = "datain";
  SAMPLING_PORT_ID_TYPE unopened = -1;
  GET_SAMPLING_PORT_ID(name, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    printf("Unexpected sampling setup validation result: %d\n", rc);
    finish();
  }
  CREATE_SAMPLING_PORT(name, 4, (PORT_DIRECTION_TYPE)2, 1000000000, &unopened,
                       &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    printf("Unexpected sampling setup validation result: %d\n", rc);
    finish();
  }
  CREATE_SAMPLING_PORT(name, 3, DESTINATION, 1000000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    printf("Sampling configuration mismatch was accepted\n");
    finish();
  }
  CREATE_SAMPLING_PORT(name, 5, DESTINATION, 1000000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    printf("Sampling configuration mismatch was accepted\n");
    finish();
  }
  CREATE_SAMPLING_PORT(name, 4, SOURCE, 1000000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    printf("Sampling configuration mismatch was accepted\n");
    finish();
  }
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, 1000000000, &id, &rc);
  if (rc != NO_ERROR) {
    printf("Port creation failed: %d\n", rc);
    finish();
  }
  SAMPLING_PORT_ID_TYPE duplicate = -1;
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, 1000000000, &duplicate, &rc);
  if (rc != NO_ACTION || duplicate != id) {
    printf("Unexpected duplicate sampling creation result: %d\n", rc);
    finish();
  }
  APEX_BYTE empty_payload[4] = {0x5a};
  MESSAGE_SIZE_TYPE empty_length = -1;
  VALIDITY_TYPE empty_validity = VALID;
  READ_SAMPLING_MESSAGE(id + 256, empty_payload, &empty_length, &empty_validity,
                        &rc);
  if (rc != INVALID_PARAM || empty_length != -1 || empty_validity != VALID ||
      empty_payload[0] != 0x5a) {
    printf("Unexpected sampling read result for out-of-range ID\n");
    finish();
  }
  READ_SAMPLING_MESSAGE(id, empty_payload, &empty_length, &empty_validity, &rc);
  if (rc != NO_ACTION || empty_length != 0 || empty_validity != INVALID ||
      empty_payload[0] != 0x5a) {
    printf("Unexpected empty sampling read result: %d\n", rc);
    finish();
  }
  SAMPLING_PORT_ID_TYPE lookup = -1;
  SAMPLING_PORT_NAME_TYPE peer_name = "dataout";
  GET_SAMPLING_PORT_ID(peer_name, &lookup, &rc);
  if (rc != INVALID_CONFIG || lookup != -1) {
    printf("Sampling lookup did not reject a peer name\n");
    finish();
  }
  GET_SAMPLING_PORT_ID(name, &lookup, &rc);
  if (rc != NO_ERROR || lookup != id) {
    printf("Local sampling lookup failed\n");
    finish();
  }
  if (pok_thread_create(&thread, &attr) != POK_ERRNO_OK) {
    printf("Thread creation failed\n");
    finish();
  }
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
