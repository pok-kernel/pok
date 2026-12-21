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

#ifdef POK_NEEDS_ARINC653_ERROR
#ifdef POK_NEEDS_ARINC653_PROCESS
#include <arinc653/arincutils.h>
#define POK_APEX_ERROR_PROCESS_REGISTRY
#endif
#include <arinc653/error.h>
#include <arinc653/types.h>
#include <core/error.h>
#include <core/syscall.h>
#include <errno.h>
#include <libc/string.h>
#include <types.h>

/*
#define HIGHEST_ERROR_CODE_VALUE POWER_FAIL
#define LOWEST_ERROR_CODE_VALUE DEADLINE_MISSED
#define CONVERT_ARINC_TO_POK_ERROR(arinc_error,pok_error) \
            switch (arinc_error ){ \
               case DEADLINE_MISSED: \
                  *pok_error = POK_ERROR_KIND_DEADLINE_MISSED; \
                  return 1; \
               case APPLICATION_ERROR: \
                  *pok_error = POK_ERROR_KIND_APPLICATION_ERROR; \
                  return 1; \
               case NUMERIC_ERROR: \
                  *pok_error = POK_ERROR_KIND_NUMERIC_ERROR; \
                  return 1; \
               case ILLEGAL_REQUEST: \
                  *pok_error = POK_ERROR_KIND_ILLEGAL_REQUEST; \
                  return 1; \
               case STACK_OVERFLOW: \
                  *pok_error = POK_ERROR_KIND_STACK_OVERFLOW; \
                  return 1; \
               case MEMORY_VIOLATION: \
                  *pok_error = POK_ERROR_KIND_MEMORY_VIOLATION; \
                  return 1; \
               case HARDWARE_FAULT: \
                  *pok_error = POK_ERROR_KIND_HARDWARE_FAULT; \
                  return 1; \
               case POWER_FAIL: \
                  *pok_error = POK_ERROR_KIND_POWER_FAIL; \
                  return 1; \
               default: \
                  return 0; \
            }
*/

#define CONVERT_ERROR_POK_TO_ARINC(pok_error, arinc_error)                     \
  switch (pok_error) {                                                         \
  case POK_ERROR_KIND_DEADLINE_MISSED:                                         \
    arinc_error = DEADLINE_MISSED;                                             \
    break;                                                                     \
  case POK_ERROR_KIND_APPLICATION_ERROR:                                       \
    arinc_error = APPLICATION_ERROR;                                           \
    break;                                                                     \
  case POK_ERROR_KIND_NUMERIC_ERROR:                                           \
    arinc_error = NUMERIC_ERROR;                                               \
    break;                                                                     \
  case POK_ERROR_KIND_ILLEGAL_REQUEST:                                         \
    arinc_error = ILLEGAL_REQUEST;                                             \
    break;                                                                     \
  case POK_ERROR_KIND_STACK_OVERFLOW:                                          \
    arinc_error = STACK_OVERFLOW;                                              \
    break;                                                                     \
  case POK_ERROR_KIND_MEMORY_VIOLATION:                                        \
    arinc_error = MEMORY_VIOLATION;                                            \
    break;                                                                     \
  case POK_ERROR_KIND_HARDWARE_FAULT:                                          \
    arinc_error = HARDWARE_FAULT;                                              \
    break;                                                                     \
  case POK_ERROR_KIND_POWER_FAIL:                                              \
    arinc_error = POWER_FAIL;                                                  \
    break;                                                                     \
  }

void REPORT_APPLICATION_MESSAGE(MESSAGE_ADDR_TYPE MESSAGE,
                                MESSAGE_SIZE_TYPE LENGTH,
                                RETURN_CODE_TYPE *RETURN_CODE) {
  if (LENGTH <= 0 || LENGTH > MAX_ERROR_MESSAGE_SIZE) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  /* Report plain text, not console control commands. */
  char report[MAX_ERROR_MESSAGE_SIZE];
  for (MESSAGE_SIZE_TYPE i = 0; i < LENGTH; ++i) {
    const APEX_BYTE byte = MESSAGE[i];
    report[i] = (byte == '\n' || byte == '\t' ||
                 (byte >= ' ' && byte != 0x7f && byte != 0xff))
                    ? (char)byte
                    : '?';
  }
  pok_ret_t result =
      pok_syscall2(POK_SYSCALL_CONSWRITE, (uint32_t)report, LENGTH);
  if (result == POK_ERRNO_OK)
    *RETURN_CODE = NO_ERROR;
  else if (result == POK_ERRNO_EINVAL)
    *RETURN_CODE = INVALID_PARAM;
  else
    *RETURN_CODE = INVALID_CONFIG;
}

void CREATE_ERROR_HANDLER(SYSTEM_ADDRESS_TYPE ENTRY_POINT,
                          STACK_SIZE_TYPE STACK_SIZE,
                          RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;
  core_ret = pok_syscall2(POK_SYSCALL_ERROR_HANDLER_CREATE,
                          (uint32_t)STACK_SIZE, (uint32_t)ENTRY_POINT);
  switch (core_ret) {
  case POK_ERRNO_OK:
    *RETURN_CODE = NO_ERROR;
    break;
  case POK_ERRNO_EXISTS:
    *RETURN_CODE = NO_ACTION;
    break;
  case POK_ERRNO_MODE:
    *RETURN_CODE = INVALID_MODE;
    break;
  default:
    *RETURN_CODE = INVALID_CONFIG;
    break;
  }
}

void GET_ERROR_STATUS(ERROR_STATUS_TYPE *ERROR_STATUS,
                      RETURN_CODE_TYPE *RETURN_CODE) {
  pok_error_status_t core_status;
  pok_ret_t core_ret;

  /* APEX consumes the pending error; the native getter only observes it. */
  /* Preserve partition-relative IDs for legacy native-only deployments. */
#ifdef POK_APEX_ERROR_PROCESS_REGISTRY
  const bool_t translate_id = pok_arinc653_processes_nb != 0;
#else
  const bool_t translate_id = FALSE;
#endif
  core_ret = pok_syscall2(POK_SYSCALL_ERROR_GET, (uint32_t)&core_status,
                          translate_id ? 2 : 1);

  if (core_ret != POK_ERRNO_OK) {
    if (core_ret == POK_ERRNO_UNAVAILABLE)
      *RETURN_CODE = NO_ACTION;
    else if (core_ret == POK_ERRNO_EPERM)
      *RETURN_CODE = INVALID_CONFIG;
    else
      *RETURN_CODE = INVALID_PARAM;
    return;
  }

  CONVERT_ERROR_POK_TO_ARINC(core_status.error_kind, ERROR_STATUS->ERROR_CODE);
  uint32_t length = core_status.msg_size;
  if (length > MAX_ERROR_MESSAGE_SIZE)
    length = MAX_ERROR_MESSAGE_SIZE;
  ERROR_STATUS->LENGTH = length;
  memcpy(ERROR_STATUS->MESSAGE, core_status.msg, length);
#ifdef POK_APEX_ERROR_PROCESS_REGISTRY
  if (translate_id)
    ERROR_STATUS->FAILED_PROCESS_ID =
        pok_arinc653_process_id_from_thread(core_status.failed_thread);
  else
#endif
    ERROR_STATUS->FAILED_PROCESS_ID = core_status.failed_thread;
  ERROR_STATUS->FAILED_ADDRESS = (SYSTEM_ADDRESS_TYPE)core_status.failed_addr;
  *RETURN_CODE = NO_ERROR;
}

void RAISE_APPLICATION_ERROR(ERROR_CODE_TYPE ERROR_CODE,
                             MESSAGE_ADDR_TYPE MESSAGE,
                             ERROR_MESSAGE_SIZE_TYPE LENGTH,
                             RETURN_CODE_TYPE *RETURN_CODE) {
  if (ERROR_CODE != APPLICATION_ERROR || LENGTH < 0 ||
      LENGTH > MAX_ERROR_MESSAGE_SIZE) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  const pok_ret_t result = pok_syscall2(
      POK_SYSCALL_ERROR_RAISE_APPLICATION_ERROR, (uint32_t)MESSAGE, LENGTH);
  *RETURN_CODE = result == POK_ERRNO_OK ? NO_ERROR : INVALID_PARAM;
}

#endif
