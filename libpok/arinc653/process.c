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
#include <core/syscall.h>
#include <core/thread.h>
#include <libc/string.h>

uint32_t pok_arinc653_processes[POK_CONFIG_NB_THREADS];
uint32_t pok_arinc653_processes_nb;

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
  int id;

  if ((id = process_name_exist(process_name)) == 0) {
    *process_id = id;
    *return_code = INVALID_CONFIG;
  } else {
    *process_id = id;
    *return_code = NO_ERROR;
  }
}

void GET_MY_ID(PROCESS_ID_TYPE *process_id, RETURN_CODE_TYPE *return_code) {
  pok_ret_t core_ret;
  uint32_t thread_id;

  core_ret = pok_thread_id(&thread_id);
  *return_code = INVALID_MODE;
  if (core_ret != POK_ERRNO_OK)
    return;

  for (uint32_t id = 1; id <= pok_arinc653_processes_nb; ++id) {
    if (pok_arinc653_processes[id] == thread_id) {
      *process_id = id;
      *return_code = NO_ERROR;
      return;
    }
  }
}

void GET_PROCESS_STATUS(PROCESS_ID_TYPE process_id,
                        PROCESS_STATUS_TYPE *process_status,
                        RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t attr;
  pok_ret_t core_ret;

  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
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
  /* Native thread status uses 0 for stopped and 1 for runnable.
   * Its remaining states all represent a blocked or delayed thread. */
  process_status->PROCESS_STATE = attr.state == 0   ? DORMANT
                                  : attr.state == 1 ? READY
                                                    : WAITING;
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
  process_status->ATTRIBUTES.STACK_SIZE = attr.stack_size;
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
  if (attributes->BASE_PRIORITY > MAX_PRIORITY_VALUE ||
      attributes->BASE_PRIORITY < MIN_PRIORITY_VALUE) {
    *return_code = INVALID_PARAM;
    return;
  }
  core_attr.priority = (uint8_t)attributes->BASE_PRIORITY;
  core_attr.entry = attributes->ENTRY_POINT;
  core_attr.period = attributes->PERIOD;
  core_attr.deadline = attributes->DEADLINE;
  core_attr.time_capacity = attributes->TIME_CAPACITY;
  core_attr.stack_size = attributes->STACK_SIZE;
  core_attr.processor_affinity = 0;

  core_ret = pok_thread_create(&core_process_id, &core_attr);
  *return_code = process_result(core_ret);
  if (core_ret == POK_ERRNO_OK) {
    pok_arinc653_processes_nb++;
    pok_arinc653_processes[pok_arinc653_processes_nb] = core_process_id;
    arinc_process_attribute[pok_arinc653_processes_nb].BASE_PRIORITY =
        attributes->BASE_PRIORITY;
    arinc_process_attribute[pok_arinc653_processes_nb].DEADLINE =
        attributes->DEADLINE;
    strcpy(arinc_process_attribute[pok_arinc653_processes_nb].NAME,
           attributes->NAME);
    *process_id = pok_arinc653_processes_nb;
  } else
    return;

  // ARINC specifies that threads shall be created in the DORMANT state
  core_ret = pok_thread_suspend_target(core_process_id);
  *return_code = process_result(core_ret);
}

void STOP_SELF() { pok_thread_stop_self(); }

void SET_PRIORITY(PROCESS_ID_TYPE process_id, PRIORITY_TYPE priority,
                  RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t core_attr;
  pok_ret_t core_ret;

  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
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
  core_ret = pok_thread_set_priority(core_process_id, priority);
  *return_code = process_result(core_ret);
}

#ifndef POK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE
void SUSPEND_SELF(SYSTEM_TIME_TYPE time_out, RETURN_CODE_TYPE *return_code) {
  (void)time_out;
  *return_code = NOT_AVAILABLE;
}

#endif

void SUSPEND(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
    *return_code = INVALID_PARAM;
    return;
  }
  pok_ret_t result = pok_syscall2(POK_SYSCALL_THREAD_SUSPEND_TARGET,
                                  pok_arinc653_processes[process_id], 1);
  *return_code = result == POK_ERRNO_READY ? NO_ACTION : process_result(result);
}

void RESUME(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
    *return_code = INVALID_PARAM;
    return;
  }
  pok_ret_t result = pok_syscall2(POK_SYSCALL_THREAD_RESUME,
                                  pok_arinc653_processes[process_id], 1);
  *return_code = result == POK_ERRNO_READY ? NO_ACTION : process_result(result);
}

void START(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  DELAYED_START(process_id, 0, return_code);
}

void STOP(PROCESS_ID_TYPE process_id, RETURN_CODE_TYPE *return_code) {
  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
    *return_code = INVALID_PARAM;
    return;
  }
  pok_ret_t result = pok_syscall2(POK_SYSCALL_THREAD_STOP,
                                  pok_arinc653_processes[process_id], 1);
  *return_code = result == POK_ERRNO_READY ? NO_ACTION : process_result(result);
}

void DELAYED_START(PROCESS_ID_TYPE process_id, SYSTEM_TIME_TYPE delay_time,
                   RETURN_CODE_TYPE *return_code) {
  pok_thread_attr_t attr;
  pok_ret_t core_ret;

  if (process_id <= 0 || (uint32_t)process_id > pok_arinc653_processes_nb) {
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
  if (delay_time < 0 || (uint64_t)delay_time > 0xffffffffull * 1000) {
    *return_code = INVALID_PARAM;
    return;
  }
  /* APEX uses nanoseconds; the native syscall accepts microseconds. */
  const uint32_t delay_us = ((uint64_t)delay_time + 999) / 1000;
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__)
  core_ret =
      pok_syscall2(POK_SYSCALL_APEX_DELAYED_START, core_process_id, delay_us);
#else
  core_ret = pok_thread_delayed_start(core_process_id, delay_us);
#endif
  if (core_ret == POK_ERRNO_OK) {
    *return_code = NO_ERROR;
  } else {
    *return_code = INVALID_PARAM;
  }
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
