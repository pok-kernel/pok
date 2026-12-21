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

/**
 * \file semaphore.c
 * \brief Provides ARINC653 API functionnalities for semaphore management.
 */

#ifdef POK_NEEDS_ARINC653_SEMAPHORE

#include <arinc653/semaphore.h>
#include <arinc653/types.h>

#include <core/lockobj.h>
#include <core/semaphore.h>
#include <core/syscall.h>
#include <libc/string.h>
#include <types.h>

#define CHECK_SEM_INIT                                                         \
  if (pok_arinc653_semaphores_initialized == 0) {                              \
    uint16_t bla;                                                              \
    for (bla = 0; bla < POK_CONFIG_ARINC653_NB_SEMAPHORES; bla++) {            \
      pok_arinc653_semaphores_layers[bla].ready = 0;                           \
    }                                                                          \
  }                                                                            \
  pok_arinc653_semaphores_initialized = 1;

pok_bool_t pok_arinc653_semaphores_initialized = 0;

typedef struct {
  pok_bool_t ready;
  pok_sem_id_t core_id;
} pok_arinc653_semaphore_layer_t;

extern char *pok_arinc653_semaphores_names[POK_CONFIG_ARINC653_NB_SEMAPHORES];
pok_arinc653_semaphore_layer_t
    pok_arinc653_semaphores_layers[POK_CONFIG_ARINC653_NB_SEMAPHORES];

static pok_bool_t valid_semaphore_id(SEMAPHORE_ID_TYPE id) {
  return id >= 0 && (uint32_t)id < POK_CONFIG_ARINC653_NB_SEMAPHORES;
}

static pok_bool_t configured_semaphore_id(const char *name,
                                          SEMAPHORE_ID_TYPE *id) {
  for (uint16_t i = 0; i < POK_CONFIG_ARINC653_NB_SEMAPHORES; ++i) {
    if (strcmp(pok_arinc653_semaphores_names[i], name) == 0) {
      *id = i;
      return TRUE;
    }
  }
  return FALSE;
}

void CREATE_SEMAPHORE(SEMAPHORE_NAME_TYPE SEMAPHORE_NAME,
                      SEMAPHORE_VALUE_TYPE CURRENT_VALUE,
                      SEMAPHORE_VALUE_TYPE MAXIMUM_VALUE,
                      QUEUING_DISCIPLINE_TYPE QUEUING_DISCIPLINE,
                      SEMAPHORE_ID_TYPE *SEMAPHORE_ID,
                      RETURN_CODE_TYPE *RETURN_CODE) {

  SEMAPHORE_ID_TYPE id;
  pok_sem_id_t sem_id;
  pok_ret_t core_ret;

  CHECK_SEM_INIT;

  *RETURN_CODE = INVALID_CONFIG;

  if (!configured_semaphore_id(SEMAPHORE_NAME, &id))
    return;

  if (pok_arinc653_semaphores_layers[id].ready) {
    *SEMAPHORE_ID = id;
    *RETURN_CODE = NO_ACTION;
    return;
  }

  if (CURRENT_VALUE < 0 || MAXIMUM_VALUE < 0 ||
      MAXIMUM_VALUE > MAX_SEMAPHORE_VALUE || CURRENT_VALUE > MAXIMUM_VALUE) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  pok_queueing_discipline_t discipline;
  switch (QUEUING_DISCIPLINE) {
  case FIFO:
    discipline = POK_QUEUEING_DISCIPLINE_FIFO;
    break;
  case PRIORITY:
    discipline = POK_QUEUEING_DISCIPLINE_PRIORITY;
    break;
  default:
    *RETURN_CODE = INVALID_PARAM;
    return;
  }
  core_ret = pok_sem_create(&sem_id, CURRENT_VALUE, MAXIMUM_VALUE, discipline);

  if (core_ret != POK_ERRNO_OK) {
    *RETURN_CODE = core_ret == POK_ERRNO_MODE ? INVALID_MODE : INVALID_CONFIG;
    return;
  }

  pok_arinc653_semaphores_layers[id].ready = 1;
  pok_arinc653_semaphores_layers[id].core_id = sem_id;

  *SEMAPHORE_ID = id;
  *RETURN_CODE = NO_ERROR;
}

void WAIT_SEMAPHORE(SEMAPHORE_ID_TYPE SEMAPHORE_ID, SYSTEM_TIME_TYPE TIME_OUT,
                    RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;

  CHECK_SEM_INIT;

  if (!valid_semaphore_id(SEMAPHORE_ID) ||
      !pok_arinc653_semaphores_layers[SEMAPHORE_ID].ready) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  const pok_sem_id_t core_id =
      pok_arinc653_semaphores_layers[SEMAPHORE_ID].core_id;
  if (TIME_OUT == 0) {
    core_ret = pok_sem_trywait(core_id);
    *RETURN_CODE = core_ret == POK_ERRNO_OK            ? NO_ERROR
                   : core_ret == POK_ERRNO_UNAVAILABLE ? NOT_AVAILABLE
                                                       : INVALID_PARAM;
    return;
  }
  const uint64_t timeout_ns = TIME_OUT < 0 ? 0 : TIME_OUT;
  core_ret = pok_sem_wait_apex_ns(core_id, timeout_ns);

  *RETURN_CODE = INVALID_PARAM;

  if (core_ret == POK_ERRNO_OK) {
    *RETURN_CODE = NO_ERROR;
  }

  if (core_ret == POK_ERRNO_TIMEOUT) {
    *RETURN_CODE = TIMED_OUT;
  }

  if (core_ret == POK_ERRNO_MODE) {
    *RETURN_CODE = INVALID_MODE;
  }
}

void SIGNAL_SEMAPHORE(SEMAPHORE_ID_TYPE SEMAPHORE_ID,
                      RETURN_CODE_TYPE *RETURN_CODE) {
  pok_ret_t core_ret;

  CHECK_SEM_INIT;

  if (!valid_semaphore_id(SEMAPHORE_ID) ||
      !pok_arinc653_semaphores_layers[SEMAPHORE_ID].ready) {
    *RETURN_CODE = INVALID_PARAM;
    return;
  }

  core_ret =
      pok_sem_signal_apex(pok_arinc653_semaphores_layers[SEMAPHORE_ID].core_id);

  if (core_ret == POK_ERRNO_OK) {
    *RETURN_CODE = NO_ERROR;
  } else if (core_ret == POK_ERRNO_READY) {
    *RETURN_CODE = NO_ACTION;
  } else {
    *RETURN_CODE = INVALID_PARAM;
  }
}

void GET_SEMAPHORE_ID(SEMAPHORE_NAME_TYPE SEMAPHORE_NAME,
                      SEMAPHORE_ID_TYPE *SEMAPHORE_ID,
                      RETURN_CODE_TYPE *RETURN_CODE) {
  SEMAPHORE_ID_TYPE id;
  CHECK_SEM_INIT;
  *RETURN_CODE = INVALID_CONFIG;
  if (configured_semaphore_id(SEMAPHORE_NAME, &id) &&
      pok_arinc653_semaphores_layers[id].ready) {
    *SEMAPHORE_ID = id;
    *RETURN_CODE = NO_ERROR;
  }
}

void GET_SEMAPHORE_STATUS(SEMAPHORE_ID_TYPE id, SEMAPHORE_STATUS_TYPE *status,
                          RETURN_CODE_TYPE *rc) {
  CHECK_SEM_INIT;
  *rc = INVALID_PARAM;
  if (!valid_semaphore_id(id) || !pok_arinc653_semaphores_layers[id].ready)
    return;
  pok_lockobj_lockattr_t attr = {
      .operation = LOCKOBJ_OPERATION_SEM_STATUS,
      .obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE,
  };
  if (pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION,
                   pok_arinc653_semaphores_layers[id].core_id,
                   (uint32_t)&attr) != POK_ERRNO_OK)
    return;
  *status = (SEMAPHORE_STATUS_TYPE){
      .CURRENT_VALUE = (uint16_t)attr.timeout,
      .MAXIMUM_VALUE = (uint16_t)(attr.timeout >> 16),
      .WAITING_PROCESSES = attr.timeout >> 32,
  };
  *rc = NO_ERROR;
}

#endif
