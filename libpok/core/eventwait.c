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

#if defined(POK_NEEDS_EVENTS) || defined(POK_NEEDS_BUFFERS) ||                 \
    defined(POK_NEEDS_BLACKBOARDS)

#include <core/event.h>
#include <core/lockobj.h>
#include <core/syscall.h>
#include <core/time.h>
#include <errno.h>
#include <types.h>

/*
 * Wait an event
 * @param id event ID
 * @param timeout_ns Time to wait in nanoseconds
 */
static pok_ret_t event_wait(pok_event_id_t id, uint64_t timeout_ns,
                            pok_lockobj_operation_t op) {
  pok_lockobj_lockattr_t lockattr;
  lockattr.operation = op;
  lockattr.timeout = timeout_ns;
  lockattr.obj_kind = POK_LOCKOBJ_KIND_EVENT;
  return pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, (uint32_t)id,
                      (uint32_t)&lockattr);
}

pok_ret_t pok_event_wait(pok_event_id_t id, uint64_t timeout_us) {
  return event_wait(id, timeout_us * 1000, LOCKOBJ_OPERATION_WAIT);
}

pok_ret_t pok_event_wait_apex(pok_event_id_t id, uint64_t timeout_us) {
  return event_wait(id, timeout_us * 1000, LOCKOBJ_OPERATION_EVENT_WAIT_APEX);
}

pok_ret_t pok_event_wait_apex_ns(pok_event_id_t id, uint64_t timeout_ns) {
  return event_wait(id, timeout_ns, LOCKOBJ_OPERATION_EVENT_WAIT_APEX);
}

pok_ret_t pok_event_check_apex_timeout(pok_event_id_t id, uint64_t timeout_ns) {
  return event_wait(id, timeout_ns, LOCKOBJ_OPERATION_EVENT_CHECK_APEX_TIMEOUT);
}

pok_ret_t pok_event_apex_deadline(pok_event_id_t id, uint64_t timeout_ns,
                                  uint64_t *deadline) {
  pok_lockobj_lockattr_t attr = {.operation =
                                     LOCKOBJ_OPERATION_EVENT_APEX_DEADLINE,
                                 .timeout = timeout_ns,
                                 .obj_kind = POK_LOCKOBJ_KIND_EVENT};
  const pok_ret_t rc = pok_syscall2(POK_SYSCALL_LOCKOBJ_OPERATION, (uint32_t)id,
                                    (uint32_t)&attr);
  if (rc == POK_ERRNO_OK)
    *deadline = attr.timeout;
  return rc;
}

pok_ret_t pok_event_wait_apex_until(pok_event_id_t id, uint64_t deadline) {
  return event_wait(id, deadline, LOCKOBJ_OPERATION_EVENT_WAIT_APEX_UNTIL);
}

#endif
