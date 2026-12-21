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

#include <arinc653/error.h>
#include <arinc653/partition.h>
#include <arinc653/sampling.h>
#include <core/time.h>

extern int apex_abi_probe(void);

_Static_assert(sizeof(APEX_INTEGER) == 4, "Expected ILP32");
_Static_assert(sizeof(RETURN_CODE_TYPE) == 4, "Expected 32-bit C enums");
_Static_assert(__builtin_offsetof(ERROR_STATUS_TYPE, FAILED_ADDRESS) == 0 &&
                   __builtin_offsetof(ERROR_STATUS_TYPE, FAILED_PROCESS_ID) ==
                       4 &&
                   __builtin_offsetof(ERROR_STATUS_TYPE, ERROR_CODE) == 8 &&
                   __builtin_offsetof(ERROR_STATUS_TYPE, LENGTH) == 12 &&
                   __builtin_offsetof(ERROR_STATUS_TYPE, MESSAGE) == 16 &&
                   sizeof(ERROR_STATUS_TYPE) == 144,
               "Part 1-5 C error-status layout on i386");

_Noreturn void _start(void) {
  int rc = apex_abi_probe();
  asm volatile("int $0x80" : : "a"(1), "b"(rc) : "memory");
  __builtin_unreachable();
}

/* Exercise the real libpok GET_TIME wrapper without a kernel in this ABI test.
 */
pok_ret_t pok_time_get(pok_time_t *value) {
  *value = 0x1122334455667788ULL;
  return POK_ERRNO_OK;
}

void GET_PARTITION_STATUS(PARTITION_STATUS_TYPE *s, RETURN_CODE_TYPE *rc) {
  *s = (PARTITION_STATUS_TYPE){11, 12, 13, 14, NORMAL, HM_PARTITION_RESTART, 3};
  *rc = NO_ERROR;
}

void GET_ERROR_STATUS(ERROR_STATUS_TYPE *s, RETURN_CODE_TYPE *rc) {
  s->ERROR_CODE = MEMORY_VIOLATION;
  s->LENGTH = 1;
  s->FAILED_PROCESS_ID = 17;
  s->FAILED_ADDRESS = (SYSTEM_ADDRESS_TYPE)0x1234;
  s->MESSAGE[0] = 42;
  s->MESSAGE[127] = 24; /* ABI sentinel at the end of the record. */
  *rc = NO_ERROR;
}

void CREATE_SAMPLING_PORT(SAMPLING_PORT_NAME_TYPE name, MESSAGE_SIZE_TYPE size,
                          PORT_DIRECTION_TYPE direction,
                          SYSTEM_TIME_TYPE period, SAMPLING_PORT_ID_TYPE *id,
                          RETURN_CODE_TYPE *rc) {
  *id = 19;
  *rc = name[0] == 'X' && name[29] == 'Z' && size == 4 &&
                direction == DESTINATION && period == 37
            ? NO_ERROR
            : INVALID_PARAM;
}

void GET_SAMPLING_PORT_STATUS(SAMPLING_PORT_ID_TYPE id,
                              SAMPLING_PORT_STATUS_TYPE *s,
                              RETURN_CODE_TYPE *rc) {
  *s = (SAMPLING_PORT_STATUS_TYPE){37, 4, DESTINATION, VALID};
  *rc = id == 19 ? NO_ERROR : INVALID_PARAM;
}
