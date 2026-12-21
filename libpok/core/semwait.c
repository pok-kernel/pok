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

/*
 * Try to lock to get a ressource from the semaphore
 * @param id ID of the semaphore
 * @param timeout_ns Time to wait in nanoseconds
 */
static pok_ret_t sem_wait(pok_sem_id_t id, uint64_t timeout_ns,
                          pok_lockobj_operation_t op) {
  pok_lockobj_lockattr_t lockattr;
  lockattr.operation = op;
  lockattr.obj_kind = POK_LOCKOBJ_KIND_SEMAPHORE;
  lockattr.timeout = timeout_ns;
  return (pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, (uint32_t)id,
                       (uint32_t)&lockattr));
}

pok_ret_t pok_sem_wait(pok_sem_id_t id, uint64_t timeout_us) {
  return sem_wait(id, timeout_us * 1000, LOCKOBJ_OPERATION_LOCK);
}

pok_ret_t pok_sem_wait_apex(pok_sem_id_t id, uint64_t timeout_us) {
  return sem_wait(id, timeout_us * 1000, LOCKOBJ_OPERATION_SEM_WAIT_APEX);
}

pok_ret_t pok_sem_wait_apex_ns(pok_sem_id_t id, uint64_t timeout_ns) {
  return sem_wait(id, timeout_ns, LOCKOBJ_OPERATION_SEM_WAIT_APEX);
}

pok_ret_t pok_sem_wait_buffer(pok_sem_id_t id, uint64_t timeout_ns) {
  return sem_wait(id, timeout_ns, LOCKOBJ_OPERATION_SEM_WAIT_BUFFER);
}

pok_ret_t pok_sem_trywait_buffer(pok_sem_id_t id) {
  return sem_wait(id, 0, LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER);
}

pok_ret_t pok_sem_trywait(pok_sem_id_t id) {
  return sem_wait(id, 0, LOCKOBJ_OPERATION_SEM_TRYWAIT);
}

#endif
