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

#ifndef __POK_KERNEL_LOCKOBJ_H__
#define __POK_KERNEL_LOCKOBJ_H__

#include <arch.h>
#include <types.h>

#ifndef POK_CONFIG_NB_LOCKOBJECTS
#define POK_CONFIG_NB_LOCKOBJECTS 0
#endif

/*
 * In POK, all locking objects are implemented in the same way. It avoids
 * code duplication and save the environnement because we will consume less
 * space on your disk and will save trees because stupid people that prints
 * the code will consume less paper.
 * Moreoever, if all lockobjects share the same code, it will be easy to
 * certify and verify the behavior of all.
 */

typedef enum {
  POK_LOCKOBJ_KIND_MUTEX = 1,
  POK_LOCKOBJ_KIND_SEMAPHORE = 2,
  POK_LOCKOBJ_KIND_EVENT = 3
} pok_lockobj_kind_t;

/* All kind of lock objects we have in the kernel */

typedef enum {
  POK_QUEUEING_DISCIPLINE_FIFO,
  POK_QUEUEING_DISCIPLINE_PRIORITY
} pok_queueing_discipline_t;

typedef enum {
  POK_LOCKOBJ_POLICY_STANDARD = 0,
  POK_LOCKOBJ_POLICY_PIP = 1,
  POK_LOCKOBJ_POLICY_PCP = 2
} pok_locking_policy_t;

typedef struct {
  uint32_t head;
  uint32_t last;
  bool_t is_empty;
  uint32_t buffer[POK_CONFIG_NB_THREADS];
} pok_lockobj_fifo_t;

typedef enum {
  LOCKOBJ_STATE_LOCK = 0,
  LOCKOBJ_STATE_UNLOCK = 1,
  LOCKOBJ_STATE_WAITEVENT = 2
} pok_mutex_state_t;

typedef struct {
  pok_lockobj_kind_t kind;
  pok_locking_policy_t locking_policy;
  pok_queueing_discipline_t queueing_policy;
  pok_sem_value_t initial_value;
  pok_sem_value_t max_value;
  uint8_t priority_ceiling; /* Only used by PCP mutexes. */
} pok_lockobj_attr_t;

typedef struct pok_lockobj {
  struct pok_lockobj *previous_ceiling;
  uint32_t owner;
  uint8_t priority_ceiling;
  uint8_t saved_priority;
  pok_spinlock_t spin;
  pok_spinlock_t eventspin;
  /* spinlock to enfoce mutual exclusion */

  pok_lockobj_fifo_t fifo;
  pok_lockobj_fifo_t event_fifo;
  /* FIFO with waiting threads */

  pok_locking_policy_t locking_policy;
  /* Locking policy */

  pok_queueing_discipline_t queueing_policy;
  /* Queueing policy */

  pok_lockobj_kind_t kind;

  bool_t apex_event_up;
  bool_t initialized;
  /* Is the mutex initialized ? */

  uint16_t current_value;
  /* The number of available resources in this lock object.
     For a non-semaphore, the value can only be 1 (object is
     available) or 0 (object is locked) */

  uint16_t max_value;
  /* For a semaphore, the maximum cap value */
} pok_lockobj_t;

typedef enum {
  LOCKOBK_LOCK_REGULAR = 1,
  LOCKOBJ_LOCK_TIMED = 2
} pok_lockobj_lock_kind_t;

typedef enum {
  LOCKOBJ_OPERATION_LOCK = 1,
  LOCKOBJ_OPERATION_UNLOCK = 2,
  LOCKOBJ_OPERATION_WAIT = 3,
  LOCKOBJ_OPERATION_SIGNAL = 4,
  LOCKOBJ_OPERATION_BROADCAST = 5,
  LOCKOBJ_OPERATION_SEM_TRYWAIT = 6,
  LOCKOBJ_OPERATION_SEM_SIGNAL = 7,
  LOCKOBJ_OPERATION_SEM_WAIT_APEX = 8,
  LOCKOBJ_OPERATION_EVENT_WAIT_APEX = 9,
  LOCKOBJ_OPERATION_EVENT_CHECK_APEX_TIMEOUT = 10,
  LOCKOBJ_OPERATION_EVENT_APEX_DEADLINE = 11,
  LOCKOBJ_OPERATION_EVENT_WAIT_APEX_UNTIL = 12,
  LOCKOBJ_OPERATION_SEM_WAIT_BUFFER = 13,
  LOCKOBJ_OPERATION_SEM_COMPLETE_BUFFER = 14,
  LOCKOBJ_OPERATION_BUFFER_WAITER_COUNT = 15,
  LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY = 16,
  LOCKOBJ_OPERATION_SEM_TRYWAIT_BUFFER = 17,
  LOCKOBJ_OPERATION_SEM_STAGE_BUFFER_PUBLICATION = 18,
  LOCKOBJ_OPERATION_SEM_STATUS = 19,
  LOCKOBJ_OPERATION_EVENT_APEX_POLL = 20,
  LOCKOBJ_OPERATION_EVENT_APEX_SET = 21,
  LOCKOBJ_OPERATION_EVENT_APEX_RESET = 22,
  LOCKOBJ_OPERATION_EVENT_APEX_WAIT = 23,
  LOCKOBJ_OPERATION_EVENT_APEX_STATUS = 24,
  LOCKOBJ_OPERATION_BLACKBOARD_APEX_WAITERS = 25,
  LOCKOBJ_OPERATION_EVENT_APEX_WAIT_UNTIL = 26
} pok_lockobj_operation_t;

typedef struct {
  pok_lockobj_operation_t operation;
  pok_lockobj_kind_t obj_kind;
  pok_lockobj_lock_kind_t lock_kind;
  uint64_t timeout;
} pok_lockobj_lockattr_t;

pok_ret_t pok_lockobj_apex_event_latch(pok_lockobj_t *obj,
                                       pok_lockobj_operation_t op);
pok_ret_t pok_lockobj_create(pok_lockobj_t *obj,
                             const pok_lockobj_attr_t *attr);
pok_ret_t pok_lockobj_init();
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
void pok_lockobj_restart_partition_ipc(uint8_t pid);
#endif
pok_ret_t pok_lockobj_partition_create(pok_lockobj_id_t *id,
                                       const pok_lockobj_attr_t *attr);
pok_ret_t pok_lockobj_lock(pok_lockobj_t *obj,
                           const pok_lockobj_lockattr_t *attr);
pok_ret_t pok_lockobj_unlock(pok_lockobj_t *obj,
                             const pok_lockobj_lockattr_t *attr);
pok_ret_t pok_lockobj_eventwait(pok_lockobj_t *obj, const uint64_t timeout);
pok_ret_t pok_lockobj_eventwait_apex(pok_lockobj_t *obj, uint64_t timeout);
#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_eventwait_framed_until(pok_lockobj_t *obj,
                                             uint64_t deadline);
void pok_lockobj_grant_framed(pok_lockobj_t *obj, uint32_t *grant,
                              pok_queueing_discipline_t discipline);
void pok_lockobj_forget_framed_wait(pok_lockobj_t *obj, uint32_t id);
#endif

uint32_t pok_lockobj_event_waiter_count(pok_lockobj_t *obj);
pok_ret_t pok_lockobj_eventsignal(pok_lockobj_t *obj);
pok_ret_t pok_lockobj_eventbroadcast(pok_lockobj_t *obj);
bool_t pok_lockobj_event_grant_all(pok_lockobj_t *obj);
pok_ret_t pok_lockobj_eventwait_direct(pok_lockobj_t *obj, uint64_t timeout);
pok_ret_t pok_lockobj_partition_wrapper(const pok_lockobj_id_t id,
                                        pok_lockobj_lockattr_t *attr);
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_cancel_apex_sem_wait(uint32_t id);
void pok_lockobj_stop_buffer_transfer(uint32_t id);
pok_ret_t pok_lockobj_complete_apex_sem_wait(uint32_t id);
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
pok_ret_t pok_lockobj_cancel_apex_event_wait(uint32_t id);
pok_ret_t pok_lockobj_complete_apex_event_wait(uint32_t id);
#endif
void pok_lockobj_fifo_init(pok_lockobj_fifo_t *fifo);
uint32_t pok_lockobj_get_head(pok_lockobj_fifo_t *fifo);
pok_ret_t pok_lockobj_enqueue(pok_lockobj_fifo_t *fifo, uint32_t thread,
                              pok_queueing_discipline_t queueing_discipline);
pok_ret_t pok_lockobj_dequeue(pok_lockobj_fifo_t *fifo);
bool_t pok_lockobj_fifo_is_empty(pok_lockobj_fifo_t *fifo);
pok_ret_t pok_lockobj_remove_thread(pok_lockobj_fifo_t *fifo, uint32_t thread);
#endif
