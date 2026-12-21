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

#ifdef POK_NEEDS_ARINC653_PROCESS

#include <core/dependencies.h>

#include <arinc653/arincutils.h>
#include <arinc653/process.h>
#include <arinc653/types.h>

#include "time-conversion.h"

#include <core/syscall.h>
#include <core/thread.h>
#include <libc/string.h>

uint32_t pok_arinc653_processes[POK_CONFIG_NB_THREADS];
uint32_t pok_arinc653_processes_nb;

static bool_t process_id_valid(PROCESS_ID_TYPE id) {
  return id > 0 && (uint32_t)id <= pok_arinc653_processes_nb;
}

static RETURN_CODE_TYPE process_result(pok_ret_t result) {
  switch (result) {
  case POK_ERRNO_OK:
    return NO_ERROR;
  case POK_ERRNO_MODE:
    return INVALID_MODE;
  case POK_ERRNO_TOOMANY:
    return INVALID_CONFIG;
  default:
    return INVALID_PARAM;
  }
}

void GET_PROCESS_ID(PROCESS_NAME_TYPE *process_name,
                    PROCESS_ID_TYPE *process_id,
                    RETURN_CODE_TYPE *return_code) {
  const uint32_t id = process_name_exist(process_name);
  if (!id) {
    *return_code = INVALID_CONFIG;
    return;
  }
  *process_id = id;
  *return_code = NO_ERROR;
}

PROCESS_ID_TYPE pok_arinc653_process_id_from_thread(uint32_t thread_id) {
  for (uint32_t id = 1; id <= pok_arinc653_processes_nb; ++id) {
    if (pok_arinc653_processes[id] == thread_id)
      return id;
  }
  return 0;
}

void GET_MY_ID(PROCESS_ID_TYPE *process_id, RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  uint32_t thread_id;

  core_ret = pok_thread_id(&thread_id);
  *return_code = INVALID_MODE;
  if (core_ret != POK_ERRNO_OK)
    return;

  const PROCESS_ID_TYPE id = pok_arinc653_process_id_from_thread(thread_id);
  if (id != 0) {
    *process_id = id;
    *return_code = NO_ERROR;
  }
}

void GET_PROCESS_STATUS(PROCESS_ID_TYPE process_id,
                        PROCESS_STATUS_TYPE *process_status,
                        RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t attr;
  pok_ret_t core_ret;

  if (!process_id_valid(process_id)) {
    *return_code = INVALID_PARAM;
    return;
  }
  uint32_t core_process_id = pok_arinc653_processes[process_id];

  core_ret = pok_thread_status(core_process_id, &attr);
  if (core_ret != POK_ERRNO_OK) {
    *return_code = INVALID_PARAM;
    return;
  }
  process_status->DEADLINE_TIME = attr.deadline;
  /* Native state numbers are not the public APEX enum. */
  switch (attr.state) {
  case 0:
    process_status->PROCESS_STATE = DORMANT;
    break;
  case 1:
    process_status->PROCESS_STATE = READY;
    break;
  case 10: /* POK_STATE_FAULTED */
    process_status->PROCESS_STATE = FAULTED;
    break;
  default:
    process_status->PROCESS_STATE = WAITING;
    break;
  }
  /* The scheduler keeps the executing thread in its runnable state. */
  uint32_t current_thread;
  if (pok_thread_id(&current_thread) == POK_ERRNO_OK &&
      current_thread == core_process_id)
    process_status->PROCESS_STATE = RUNNING;
  strcpy(process_status->ATTRIBUTES.NAME,
         arinc_process_attribute[process_id].NAME);
  process_status->ATTRIBUTES.BASE_PRIORITY =
      arinc_process_attribute[process_id].BASE_PRIORITY;
  process_status->ATTRIBUTES.DEADLINE =
      arinc_process_attribute[process_id].DEADLINE;
  process_status->CURRENT_PRIORITY = attr.priority;
  process_status->ATTRIBUTES.PERIOD = attr.period;
  process_status->ATTRIBUTES.TIME_CAPACITY = attr.time_capacity;
  process_status->ATTRIBUTES.ENTRY_POINT = attr.entry;
  process_status->ATTRIBUTES.STACK_SIZE =
      arinc_process_attribute[process_id].STACK_SIZE;
  *return_code = NO_ERROR;
}

void CREATE_PROCESS(PROCESS_ATTRIBUTE_TYPE *attributes,
                    PROCESS_ID_TYPE *process_id,
                    RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t core_attr;
  pok_ret_t core_ret;
  uint32_t core_process_id;

  if (pok_arinc653_processes_nb + 1 >= POK_CONFIG_NB_THREADS) {
    *return_code = INVALID_CONFIG;
    return;
  }
  if (process_name_exist(&attributes->NAME)) {
    *return_code = NO_ACTION;
    return;
  }
  if (attributes->STACK_SIZE == 0 || attributes->PERIOD == 0 ||
      attributes->BASE_PRIORITY > MAX_PRIORITY_VALUE ||
      attributes->BASE_PRIORITY < MIN_PRIORITY_VALUE ||
      (attributes->PERIOD > 0 &&
       attributes->TIME_CAPACITY > attributes->PERIOD)) {
    *return_code = INVALID_PARAM;
    return;
  }
  core_attr.priority = (uint8_t)attributes->BASE_PRIORITY;
  core_attr.entry = attributes->ENTRY_POINT;
  core_attr.period =
      attributes->PERIOD < 0 ? INFINITE_TIME_VALUE : attributes->PERIOD;
  core_attr.deadline = attributes->DEADLINE;
  core_attr.time_capacity = attributes->TIME_CAPACITY < 0
                                ? INFINITE_TIME_VALUE
                                : attributes->TIME_CAPACITY;
  core_attr.stack_size = attributes->STACK_SIZE;
  core_attr.processor_affinity = 0;

#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__)
  core_ret = pok_syscall2(POK_SYSCALL_APEX_THREAD_CREATE,
                          (uint32_t)&core_process_id, (uint32_t)&core_attr);
#else
  core_ret = pok_thread_create(&core_process_id, &core_attr);
#endif
  *return_code =
      core_ret == POK_ERRNO_SIZE ? INVALID_CONFIG : process_result(core_ret);
  if (core_ret == POK_ERRNO_OK) {
    pok_arinc653_processes_nb++;
    pok_arinc653_processes[pok_arinc653_processes_nb] = core_process_id;
    arinc_process_attribute[pok_arinc653_processes_nb].BASE_PRIORITY =
        attributes->BASE_PRIORITY;
    arinc_process_attribute[pok_arinc653_processes_nb].DEADLINE =
        attributes->DEADLINE;
    arinc_process_attribute[pok_arinc653_processes_nb].STACK_SIZE =
        attributes->STACK_SIZE;
    strcpy(arinc_process_attribute[pok_arinc653_processes_nb].NAME,
           attributes->NAME);
    *process_id = pok_arinc653_processes_nb;
  } else
    return;

  // ARINC specifies that threads shall be created in the DORMANT state
  core_ret = pok_thread_suspend_target(core_process_id);
  *return_code = process_result(core_ret);
}

void STOP_SELF() { pok_syscall2(POK_SYSCALL_THREAD_STOPSELF, 0, 1); }

void SET_PRIORITY(PROCESS_ID_TYPE process_id, PRIORITY_TYPE priority,
                  RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t core_attr;
  pok_ret_t core_ret;

  if (!process_id_valid(process_id)) {
    *return_code = INVALID_PARAM;
    return;
  }
  uint32_t core_process_id = pok_arinc653_processes[process_id];

  core_ret = pok_thread_status(core_process_id, &core_attr);
  if (core_ret != POK_ERRNO_OK) {
    *return_code = INVALID_PARAM;
    return;
  }
  if (priority > MAX_PRIORITY_VALUE || priority < MIN_PRIORITY_VALUE) {
    *return_code = INVALID_PARAM;
    return;
  }
  if (core_attr.state == DORMANT) {
    *return_code = INVALID_MODE;
    return;
  }
  core_ret =
      pok_syscall2(POK_SYSCALL_APEX_SET_PRIORITY, core_process_id, priority);
  *return_code = process_result(core_ret);
}

#ifndef POK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE
void SUSPEND_SELF(SYSTEM_TIME_TYPE time_out, RETURN_CODE_TYPE *return_code) {
  (void)time_out;
  *return_code = NOT_AVAILABLE;
}

#endif

static void control_peer(pok_syscall_id_t operation, PROCESS_ID_TYPE id,
                         RETURN_CODE_TYPE *return_code) {
  if (!process_id_valid(id)) {
    *return_code = INVALID_PARAM;
    return;
  }
  const pok_ret_t result =
      pok_syscall2(operation, pok_arinc653_processes[id], 1);
  *return_code = result == POK_ERRNO_READY ? NO_ACTION : process_result(result);
}

void SUSPEND(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  control_peer(POK_SYSCALL_THREAD_SUSPEND_TARGET, process_id, return_code);
}

void RESUME(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  control_peer(POK_SYSCALL_THREAD_RESUME, process_id, return_code);
}

void START(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  DELAYED_START(process_id, 0, return_code);
}

void STOP(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  control_peer(POK_SYSCALL_THREAD_STOP, process_id, return_code);
}

void DELAYED_START(PROCESS_ID_TYPE process_id, SYSTEM_TIME_TYPE delay_time,
                   RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t attr;
  pok_ret_t core_ret;

  if (!process_id_valid(process_id)) {
    *return_code = INVALID_PARAM;
    return;
  }
  uint32_t core_process_id = pok_arinc653_processes[process_id];

  core_ret = pok_thread_status(core_process_id, &attr);
  if (core_ret != POK_ERRNO_OK) {
    *return_code = INVALID_PARAM;
    return;
  }
  if (attr.state != DORMANT) {
    *return_code = NO_ACTION;
    return;
  }
  if (delay_time < 0 || (attr.period != (uint64_t)INFINITE_TIME_VALUE &&
                         (uint64_t)delay_time >= attr.period)) {
    *return_code = INVALID_PARAM;
    return;
  }
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(__arm__) || defined(__riscv)
  core_ret = pok_syscall2(POK_SYSCALL_APEX_DELAYED_START, core_process_id,
                          (uint32_t)&delay_time);
#else
  if ((uint64_t)delay_time > 0xffffffffull * 1000) {
    *return_code = INVALID_PARAM;
    return;
  }
  core_ret =
      pok_thread_delayed_start(core_process_id, apex_ns_to_us_ceil(delay_time));
#endif
  *return_code = core_ret == POK_ERRNO_OK     ? NO_ERROR
                 : core_ret == POK_ERRNO_SIZE ? INVALID_CONFIG
                                              : INVALID_PARAM;
}

#ifndef POK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE
void LOCK_PREEMPTION(LOCK_LEVEL_TYPE *lock_level,
                     RETURN_CODE_TYPE *return_code) {
  (void)lock_level;
  *return_code = NOT_AVAILABLE;
}

void UNLOCK_PREEMPTION(LOCK_LEVEL_TYPE *lock_level,
                       RETURN_CODE_TYPE *return_code)

{
  (void)lock_level;
  *return_code = NOT_AVAILABLE;
}
#endif

#endif
