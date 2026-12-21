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

#include <arinc653/sampling.h>
#include <core/syscall.h>
#include <libc/stdio.h>

#include <core/time.h>

static void pause_polling(void) {
#ifdef __riscv
  pok_time_t before, now;
  if (pok_time_gettick(&before) != POK_ERRNO_OK)
    return;
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return;
  } while (now - before < 1000000);
#else
  asm volatile("wfi");
#endif
}

int main(void) {
  SAMPLING_PORT_NAME_TYPE name = "updates_in";
  SAMPLING_PORT_ID_TYPE id, found;
  SAMPLING_PORT_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE size;
  VALIDITY_TYPE valid;
  uint32_t value, count = 0;
  SAMPLING_PORT_ID_TYPE unopened = -1;
  GET_SAMPLING_PORT_ID(name, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    return 12;
  }
  CREATE_SAMPLING_PORT(name, 4, (PORT_DIRECTION_TYPE)2, 100000000, &unopened,
                       &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    return 12;
  }
  CREATE_SAMPLING_PORT(name, 3, DESTINATION, 100000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    return 12;
  }
  CREATE_SAMPLING_PORT(name, 5, DESTINATION, 100000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    return 12;
  }
  CREATE_SAMPLING_PORT(name, 4, SOURCE, 100000000, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1) {
    return 12;
  }
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, 0, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1)
    return 14;
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, -1, &unopened, &rc);
  if (rc != INVALID_CONFIG || unopened != -1)
    return 14;
  /* Distinct from the deployed 100 ms and not a whole microsecond. */
  const SYSTEM_TIME_TYPE refresh = 40000001;
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, refresh, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  found = -1;
  CREATE_SAMPLING_PORT(name, 4, DESTINATION, 100000000, &found, &rc);
  if (rc != NO_ACTION || found != id)
    return 10;
  size = -1;
  valid = VALID;
  value = 0x5a;
  READ_SAMPLING_MESSAGE(id + 256, (MESSAGE_ADDR_TYPE)&value, &size, &valid,
                        &rc);
  if (rc != INVALID_PARAM || size != -1 || valid != VALID || value != 0x5a)
    return 15;
  MESSAGE_SIZE_TYPE overlapping = -1;
  READ_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&overlapping, &overlapping,
                        &valid, &rc);
  if (rc != INVALID_PARAM || overlapping != -1 || valid != VALID)
    return 17;
  READ_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, &size, &valid, &rc);
  if (rc != NO_ACTION || size != 0 || valid != INVALID || value != 0x5a)
    return 11;
  GET_SAMPLING_PORT_ID(name, &found, &rc);
  if (rc != NO_ERROR || found != id)
    return 2;
  SAMPLING_PORT_NAME_TYPE missing = "unknown";
  found = -1;
  GET_SAMPLING_PORT_ID(missing, &found, &rc);
  if (rc != INVALID_CONFIG || found != -1)
    return 9;
  for (MESSAGE_SIZE_TYPE length = 0; length >= -1; --length) {
    WRITE_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, length, &rc);
    if (rc != INVALID_PARAM)
      return 16;
  }
  WRITE_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
  if (rc != INVALID_MODE)
    return 3;
  READ_SAMPLING_MESSAGE(id, 0, &size, &valid, &rc);
  if (rc != INVALID_PARAM)
    return 4;
  do {
    READ_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, &size, &valid, &rc);
    if (rc == NO_ACTION)
      pause_polling();
  } while (rc == NO_ACTION);
  if (rc != NO_ERROR || size != 4 || value != 2 || valid != VALID)
    return 5;
  pok_time_t last_read, now;
  if (pok_time_gettick(&last_read) != POK_ERRNO_OK)
    return 6;
  do {
    pause_polling();
    if (pok_time_gettick(&now) != POK_ERRNO_OK || ++count > 500)
      return 6;
  } while (now - last_read <= 55000000);
  GET_SAMPLING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.LAST_MSG_VALIDITY != VALID)
    return 13;
  READ_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, &size, &valid, &rc);
  if (rc != NO_ERROR || size != 4 || value != 2 || valid != INVALID)
    return 6;
  GET_SAMPLING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.LAST_MSG_VALIDITY != INVALID ||
      status.REFRESH_PERIOD != refresh || status.MAX_MESSAGE_SIZE != 4 ||
      status.PORT_DIRECTION != DESTINATION)
    return 7;
  printf("[sampling] latest value, expiry and endpoint checks passed\n");
  pok_syscall0(POK_SYSCALL_SHUTDOWN);
  return 8;
}
