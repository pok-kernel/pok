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

#ifndef __POK_THREAD_H__
#define __POK_THREAD_H__

#include <core/multiprocessing.h>
#include <core/sched.h>
#include <errno.h>
#include <pok-buffer-ring-state.h>
#include <types.h>

/*
 * In POK, we add a kernel thread and an idle thread. The kernel
 * thread is used to execute kernel code while the idle thread
 * is used to save processor resources.
 */

#define KERNEL_THREAD (POK_CONFIG_NB_THREADS - 1)
#define IDLE_THREAD (POK_CONFIG_NB_THREADS - 2 - (uint32_t)(pok_get_proc_id()))

#define INFINITE_TIME_VALUE (-1)
#define POK_THREAD_DEFAULT_TIME_CAPACITY INFINITE_TIME_VALUE

#define POK_THREAD_MAX_PRIORITY 200

/*
 * DEFAULT_STACK_SIZE if the stack size of regulard threads
 * IDLE_STACK_SIZE is the stack size of the idle thread
 */
#define DEFAULT_STACK_SIZE 8192
#define IDLE_STACK_SIZE DEFAULT_STACK_SIZE

#ifndef POK_USER_STACK_SIZE
#define POK_USER_STACK_SIZE DEFAULT_STACK_SIZE
#endif

typedef struct {
  uint8_t priority;
#ifdef POK_HAS_FIFO_SCHEDULER
  uint64_t ready_time;
  uint64_t ready_order;
#endif
  int64_t period;
  uint64_t deadline;
  int64_t time_capacity;
  int64_t remaining_time_capacity;
  uint64_t next_activation;
  pok_state_t state;
  uint64_t end_time;
  uint64_t wakeup_time;
  bool_t timer_sleep;
  bool_t apex_start_pending;
  void *entry;
  uint8_t partition;
  uint32_t sp;
  uint32_t init_stack_addr;
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_NEEDS_SMALL_APEX_WORKER) ||                                    \
    defined(POK_CONFIG_SMALL_APEX_HANDLER_MASK)
  uint32_t initial_context;
#endif
#ifdef POK_NEEDS_LOCKOBJECTS
#if POK_CONFIG_NB_PROCESSORS == 1
  struct pok_lockobj *apex_sem_wait;
  struct pok_lockobj *apex_buffer_reserved;
  struct pok_lockobj *apex_buffer_copy;
  struct pok_lockobj *apex_buffer_publication;
  pok_buffer_ring_state_t *apex_buffer_ring;
  pok_buffer_ring_state_t apex_buffer_snapshot;
  uint64_t apex_sem_deadline;
  bool_t apex_sem_granted;
  bool_t apex_sem_buffer_wait;
#if defined(POK_ARCH_SPARC) || defined(POK_CONFIG_SMALL_SEMAPHORE_MASK)
  bool_t apex_sem_pending;
#endif
#endif
  struct pok_lockobj *ceiling_top;
  struct pok_lockobj *ceiling_wait;
#endif
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  struct pok_lockobj *apex_event_wait;
  uint64_t apex_event_deadline;
  bool_t apex_event_signaled;
#ifdef POK_NEEDS_PORTS_QUEUEING
  struct pok_lockobj *apex_framed_grant;
#endif

#ifdef POK_ARCH_SPARC
  bool_t apex_event_pending;
  bool_t apex_framed_queue_pending;
#endif
#endif
  uint8_t base_priority;
  uint8_t processor_affinity;
  /* stack pointer
   * FIXME: this is platform-dependent code, we have to handle that ! */
} pok_thread_t;

static inline bool_t pok_thread_has_apex_timer(const pok_thread_t *thread) {
  return thread->timer_sleep || thread->apex_start_pending;
}

static inline bool_t
pok_thread_waiting_for_release(const pok_thread_t *thread) {
  return thread->state == POK_STATE_WAIT_NEXT_ACTIVATION ||
         (thread->apex_start_pending &&
          (thread->state == POK_STATE_WAITING ||
           thread->state == POK_STATE_DELAYED_START));
}

typedef struct {
  uint8_t priority; /* Priority is from 0 to 255 */
  uint8_t processor_affinity;
  void *entry; /* entrypoint of the thread  */
  uint64_t period;
  uint64_t deadline;
  uint64_t time_capacity;
  uint32_t stack_size;
  pok_state_t state;
} pok_thread_attr_t;
/*
 * Attributes given to create a thread
 */

void pok_thread_init(void);
void pok_idle_thread_init(void);
pok_ret_t pok_thread_create(uint8_t *thread_id, const pok_thread_attr_t *attr);
pok_ret_t pok_thread_sleep(const uint32_t us);
pok_ret_t pok_thread_sleep_at(uint64_t deadline);
pok_ret_t pok_thread_sleep_until(const uint32_t us);
pok_ret_t pok_thread_suspend(void);
void pok_thread_start(void (*entry)(), unsigned int id);
pok_ret_t pok_thread_suspend(void);
pok_ret_t pok_thread_restart(const uint32_t tid);
pok_ret_t pok_thread_delayed_start(const uint32_t id, const uint32_t us);
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_NEEDS_SMALL_APEX_WORKER)
pok_ret_t pok_thread_delayed_start_apex(uint32_t id, uint64_t ns);
#endif
pok_ret_t pok_thread_get_status(const uint32_t id, pok_thread_attr_t *attr);
pok_ret_t pok_thread_set_priority(const uint32_t id, const uint32_t priority);
pok_ret_t pok_thread_set_priority_apex(uint32_t id, uint32_t priority);
pok_ret_t pok_thread_update_priority_apex(uint32_t id, uint32_t priority,
                                          bool_t *reschedule);
pok_ret_t pok_thread_resume(const uint32_t id);
pok_ret_t pok_thread_suspend_target(const uint32_t id);
pok_ret_t pok_thread_suspend_apex(uint32_t id);
pok_ret_t pok_thread_resume_apex(uint32_t id);
pok_ret_t pok_thread_stop_apex(uint32_t id);
pok_ret_t pok_partition_thread_create(uint32_t *thread_id,
                                      const pok_thread_attr_t *attr,
                                      const uint8_t partition_id);

extern pok_thread_t pok_threads[POK_CONFIG_NB_THREADS];

#define POK_CURRENT_THREAD pok_threads[POK_SCHED_CURRENT_THREAD]

#endif /* __POK_THREAD_H__ */
