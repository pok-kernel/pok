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

#include <core/dependencies.h>

#ifdef POK_NEEDS_SEMAPHORES
#include <core/lockobj.h>
#include <core/semaphore.h>
#include <core/syscall.h>
#include <errno.h>
#include <types.h>

static pok_ret_t sem_signal(pok_sem_id_t id, pok_lockobj_operation_t op) {
  pok_lockobj_lockattr_t lockattr;
  lockattr.operation = op;
  lockattr.obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE;
  return pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, (uint32_t)id,
                      (uint32_t)&lockattr);
}

pok_ret_t pok_sem_signal(pok_sem_id_t id) {
  return sem_signal(id, LOCKOBJ_OPERATION_UNLOCK);
}

pok_ret_t pok_sem_signal_apex(pok_sem_id_t id) {
  return sem_signal(id, LOCKOBJ_OPERATION_SEM_SIGNAL);
}

pok_ret_t pok_sem_begin_buffer_copy(pok_sem_id_t copy_lock, void *ring) {
  pok_lockobj_lockattr_t attr = {
      .operation = LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY,
      .obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE,
      .timeout = (uint32_t)ring,
  };
  return pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, copy_lock,
                      (uint32_t)&attr);
}

static pok_ret_t buffer_publication(pok_sem_id_t published,
                                    pok_sem_id_t copy_lock,
                                    pok_lockobj_operation_t op) {
  pok_lockobj_lockattr_t attr = {
      .operation = op,
      .obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE,
      .timeout = copy_lock,
  };
  return pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, (uint32_t)published,
                      (uint32_t)&attr);
}

pok_ret_t pok_sem_stage_buffer_publication(pok_sem_id_t published,
                                           pok_sem_id_t copy_lock) {
  return buffer_publication(published, copy_lock,
                            LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION);
}

pok_ret_t pok_sem_complete_buffer(pok_sem_id_t published,
                                  pok_sem_id_t copy_lock) {
  return buffer_publication(published, copy_lock,
                            LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER);
}

#endif
