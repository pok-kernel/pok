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
 **\\file   sched.c
 **\\brief  Function for partitions and kernel scheduling
 **\\author Julien Delange
 */

#include <arch.h>
#include <assert.h>
#include <types.h>

#include <core/apex-period-time.h>
#include <core/sched.h>
#include <core/thread.h>
#include <core/time.h>

#include <arch.h>
#include <arch/x86/ipi.h>
#include <core/partition.h>

#if defined(POK_NEEDS_MIDDLEWARE) || defined(POK_NEEDS_PORTS_QUEUEING)
#include <middleware/port.h>
#endif

#include <dependencies.h>

#include <core/debug.h>
#include <core/error.h>
#include <core/instrumentation.h>

#ifdef POK_NEEDS_LOCKOBJECTS
#include <core/lockobj.h>

extern pok_lockobj_t pok_partitions_lockobjs[];
#endif

/* Synchronous UART output from the scheduler can overrun a partition slot
 * on the physical Pico 2. Keep assertions and fault diagnostics enabled. */
#if defined(POK_NEEDS_DEBUG) &&                                                \
    (!defined(__riscv) || defined(POK_RP2350_RISCV_QEMU)) &&                   \
    (!defined(POK_ARM_RP2350) || defined(POK_RP2350_QEMU))
#define POK_SCHED_TRACE 1
#endif

extern pok_thread_t pok_threads[];

#ifdef POK_SCHED_TRACE
static const char *state_names[] = {"stopped",
                                    "runnable",
                                    "waiting",
                                    "lock",
                                    "waiting next activation",
                                    "delayed start",
                                    "suspended",
                                    "suspended sleep",
                                    "suspended semaphore",
                                    "suspended event",
                                    "faulted"};
static const char *state_name(unsigned int state) {
  return state < sizeof(state_names) / sizeof(*state_names) ? state_names[state]
                                                            : "unknown";
}
#endif

extern pok_partition_t pok_partitions[];

/**
 * \brief The variable that contains the value of partition currently being
 * executed
 */
uint8_t pok_current_partition;
#ifdef POK_ARCH_X86
rendezvous fence, barr;
#endif

void pok_sched_partition_switch();

#if defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_PORTS_QUEUEING)
extern void pok_port_flushall(void);
extern void pok_port_flush_partition(uint8_t);
#endif

uint64_t pok_sched_slots[POK_CONFIG_SCHEDULING_NBSLOTS] =
    (uint64_t[])POK_CONFIG_SCHEDULING_SLOTS;
uint8_t pok_sched_slots_allocation[POK_CONFIG_SCHEDULING_NBSLOTS] =
    (uint8_t[])POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION;

bool_t pok_sched_apex_processing_start(uint8_t partition, uint64_t now,
                                       uint64_t *release) {
#ifdef POK_CONFIG_SCHEDULING_PERIODIC_STARTS
  static const uint8_t starts[POK_CONFIG_SCHEDULING_NBSLOTS] =
      POK_CONFIG_SCHEDULING_PERIODIC_STARTS;
  return pok_apex_next_processing_start(
      now, POK_CONFIG_SCHEDULING_MAJOR_FRAME, pok_sched_slots,
      pok_sched_slots_allocation, starts, POK_CONFIG_SCHEDULING_NBSLOTS,
      partition, release);
#else
  /* The legacy tables do not distinguish periodic-processing windows. */
  (void)partition;
  *release = now;
  return TRUE;
#endif
}

uint64_t pok_sched_next_deadline;
uint64_t pok_sched_next_major_frame;
uint64_t pok_sched_next_flush; // variable used to handle user defined
                               // flushing period, i.e. distinct from
                               // MAF and from partition slot
                               // boundaries

uint8_t pok_sched_current_slot =
    0; /* Which slot are we executing at this time ?*/

#if defined(POK_ARCH_X86) && defined(POK_NEEDS_LOCKOBJECTS)
extern int spinlocks[POK_CONFIG_NB_PROCESSORS];
#endif

void pok_sched_thread_switch(void);

/**
 *\\brief Init scheduling service
 */

void pok_sched_init(void) {
  /*
   * We check that the total time of time frame
   * corresponds to the sum of each slot
   */
  uint64_t total_time;
  uint8_t slot;
#ifdef POK_ARCH_X86
  fence = barr = 0;
#endif

  total_time = 0;

  for (slot = 0; slot < POK_CONFIG_SCHEDULING_NBSLOTS; slot++) {
    total_time = total_time + pok_sched_slots[slot];
  }

  if (total_time != POK_CONFIG_SCHEDULING_MAJOR_FRAME) {
#ifdef POK_SCHED_TRACE
    printf("Major frame is not compliant with all time slots\n");
#endif
    pok_kernel_error(POK_ERROR_KIND_KERNEL_CONFIG);
  }

  pok_sched_current_slot = 0;
  pok_sched_next_major_frame = POK_CONFIG_SCHEDULING_MAJOR_FRAME;
  pok_sched_next_deadline = pok_sched_slots[0];
  pok_sched_next_flush = 0;
  pok_current_partition = pok_sched_slots_allocation[0];
}

uint8_t pok_sched_get_priority_min(const pok_sched_t sched_type) {
  (void)sched_type;
  /* At this time, we only support one scheduler */
  return 0;
}

uint8_t pok_sched_get_priority_max(const pok_sched_t sched_type) {
  (void)sched_type;
  /* At this time, we only support one scheduler */
  return 255;
}

uint8_t pok_elect_partition() {
  uint8_t next_partition = POK_SCHED_CURRENT_PARTITION;
#if POK_CONFIG_NB_PARTITIONS > 1 || defined(POK_ARCH_ARM) ||                   \
    defined(POK_ARCH_RISCV)
  uint64_t now = POK_GETTICK();

  if (pok_sched_next_deadline <= now) {
    /* Here, we change the partition */
#if defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_PORTS_QUEUEING)
#if defined(POK_FLUSH_PERIOD)
    // Flush periodically all partition ports
    // nb : Flush periodicity is a multiple of POK time base.
    if (pok_sched_next_flush <= now) {
      pok_sched_next_flush += POK_FLUSH_PERIOD;
      pok_port_flushall();
    }
#elif defined(POK_NEEDS_FLUSH_ON_WINDOWS)
    // Flush only the ports of the partition that just finished its slot
    if ((pok_sched_next_deadline <= now)) {
      pok_port_flush_partition(pok_current_partition);
    }
#else  // activate default flushing policy at each Major Frame beginning
    if (pok_sched_next_major_frame <= now) {
      pok_sched_next_major_frame =
          pok_sched_next_major_frame + POK_CONFIG_SCHEDULING_MAJOR_FRAME;
      pok_port_flushall();
    }
#endif /* defined POK_FLUSH_PERIOD || POK_NEEDS_FLUSH_ON_WINDOWS */
#endif /* defined (POK_NEEDS_PORTS....) */

    pok_sched_current_slot =
        (pok_sched_current_slot + 1) % POK_CONFIG_SCHEDULING_NBSLOTS;
    pok_sched_next_deadline =
        pok_sched_next_deadline + pok_sched_slots[pok_sched_current_slot];
    /*
        *  FIXME : current debug session about exceptions-handled
          printf ("Switch from partition %d to partition %d\n",
       pok_current_partition, pok_sched_current_slot); printf ("old current
       thread = %d\n", POK_SCHED_CURRENT_THREAD);

          printf ("new current thread = %d\n",
       CURRENT_THREAD(pok_partitions[pok_sched_current_slot])); printf ("new
       prev current thread = %d\n",
       pok_partitions[pok_sched_current_slot].prev_thread);
          */
    next_partition = pok_sched_slots_allocation[pok_sched_current_slot];
  }
#endif

  return next_partition;
}

#ifdef POK_HAS_FIFO_SCHEDULER
#if POK_CONFIG_NB_PROCESSORS != 1
#error "FIFO partition scheduling currently requires a single processor"
#endif

static uint64_t ready_order;

static bool_t uses_fifo(uint8_t partition) {
  pok_sched_t policy = pok_partitions[partition].sched;
  return policy == POK_SCHED_FIFO || policy == POK_SCHED_FIFO_NONPREEMPTIVE;
}

static void pok_sched_make_ready(uint32_t id, uint64_t ready_time) {
  pok_thread_t *thread = &pok_threads[id];
  if (thread->state != POK_STATE_RUNNABLE && uses_fifo(thread->partition)) {
    thread->ready_time = ready_time;
    thread->ready_order = ++ready_order;
  }
  thread->state = POK_STATE_RUNNABLE;
}

void pok_sched_requeue_ready(uint32_t id) {
  pok_thread_t *thread = &pok_threads[id];
  if (thread->state == POK_STATE_RUNNABLE &&
      pok_partitions[thread->partition].sched == POK_SCHED_FIFO) {
    thread->ready_time = POK_GETTICK();
    thread->ready_order = ++ready_order;
  }
}

/* A sleeping partition may discover several due releases together. Their
 * scheduled ready times order them; the ticket breaks ties in insertion order.
 */
static bool_t ready_before(const pok_thread_t *a, const pok_thread_t *b) {
  return a->ready_time < b->ready_time ||
         (a->ready_time == b->ready_time && a->ready_order < b->ready_order);
}

uint32_t pok_sched_part_fifo(uint32_t low, uint32_t high, uint32_t prev,
                             uint32_t current) {
  (void)prev;
  (void)current;
  uint32_t best = IDLE_THREAD;
  for (uint32_t id = low; id < high; ++id) {
    const pok_thread_t *candidate = &pok_threads[id];
    const pok_thread_t *head = &pok_threads[best];
    if (candidate->state == POK_STATE_RUNNABLE &&
        (best == IDLE_THREAD || candidate->priority > head->priority ||
         (candidate->priority == head->priority &&
          ready_before(candidate, head)))) {
      best = id;
    }
  }
  return best;
}

uint32_t pok_sched_part_fifo_nonpreemptive(uint32_t low, uint32_t high,
                                           uint32_t prev, uint32_t current) {
  (void)prev;
  if (current >= low && current < high &&
      pok_threads[current].state == POK_STATE_RUNNABLE)
    return current;

  uint32_t best = IDLE_THREAD;
  for (uint32_t id = low; id < high; ++id) {
    const pok_thread_t *candidate = &pok_threads[id];
    const pok_thread_t *head = &pok_threads[best];
    if (candidate->state == POK_STATE_RUNNABLE &&
        (best == IDLE_THREAD || ready_before(candidate, head))) {
      best = id;
    }
  }
  return best;
}
#endif

static void ready_error_handler(pok_partition_t *part);

uint32_t pok_elect_thread(uint8_t new_partition_id) {
  uint64_t now = POK_GETTICK();
  pok_partition_t *new_partition = &(pok_partitions[new_partition_id]);

#if POK_CONFIG_NB_PROCESSORS == 1
  /* The stopped handler's old kernel stack must no longer be active. */
  if (new_partition->mode == POK_PARTITION_MODE_NORMAL &&
      new_partition->thread_error != 0 &&
      new_partition->thread_error != POK_SCHED_CURRENT_THREAD &&
      pok_threads[new_partition->thread_error].state == POK_STATE_STOPPED &&
      pok_error_pending(new_partition_id)) {
    ready_error_handler(new_partition);
    return new_partition->thread_error;
  }
#endif

  /*
   * We unlock all WAITING threads if the waiting time is passed
   */
  uint8_t i; /* i is used to browse the partition. We support
              * only 255 partitions are max, so, we use an uin8_t
              * type
              */
  pok_thread_t *thread;
  for (i = 0; i < new_partition->nthreads; i++) {
    thread = &(pok_threads[new_partition->thread_index_low + i]);

    if (thread->processor_affinity == pok_get_proc_id()) {

#if defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING) ||     \
    defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_THREAD_SLEEP) ||    \
    defined(POK_NEEDS_THREAD_SLEEP_UNTIL) || defined(POK_HAS_FIFO_SCHEDULER)
      if ((thread->state == POK_STATE_WAITING) && (thread->wakeup_time <= now)
#if defined(POK_HAS_FIFO_SCHEDULER) && !defined(POK_NEEDS_LOCKOBJECTS) &&      \
    !defined(POK_NEEDS_PORTS_QUEUEING) &&                                      \
    !defined(POK_NEEDS_PORTS_SAMPLING) && !defined(POK_NEEDS_THREAD_SLEEP) &&  \
    !defined(POK_NEEDS_THREAD_SLEEP_UNTIL)
          && uses_fifo(new_partition_id)
#endif
      ) {
        thread->apex_start_pending = FALSE;
#ifdef POK_HAS_FIFO_SCHEDULER
        pok_sched_make_ready(new_partition->thread_index_low + i,
                             thread->wakeup_time);
#else
        thread->state = POK_STATE_RUNNABLE;
#endif
      }
#endif

      if ((thread->state == POK_STATE_WAIT_NEXT_ACTIVATION) &&
          (thread->next_activation <= now)) {
        assert(thread->time_capacity);
        thread->apex_start_pending = FALSE;
#ifdef POK_HAS_FIFO_SCHEDULER
        pok_sched_make_ready(new_partition->thread_index_low + i,
                             thread->next_activation);
#else
        thread->state = POK_STATE_RUNNABLE;
#endif
        thread->remaining_time_capacity = thread->time_capacity;
        thread->next_activation = thread->next_activation + thread->period;
      }
    }
  }

  /*
   * We elect the thread to be executed.
   */
  uint32_t elected;
  switch (new_partition->mode) {
  case POK_PARTITION_MODE_INIT_COLD:
  case POK_PARTITION_MODE_INIT_WARM:
    if (pok_get_proc_id() == new_partition->thread_main_proc) {
      if ((new_partition->thread_error != 0) &&
          (pok_threads[new_partition->thread_error].state !=
           POK_STATE_STOPPED)) {
        elected = new_partition->thread_error;
      } else {
        elected = new_partition->thread_main;
      }

      elected = new_partition->thread_main;
    } else
      elected = IDLE_THREAD;
    break;

  case POK_PARTITION_MODE_NORMAL:
    if ((CURRENT_THREAD(*new_partition) == new_partition->thread_error) &&
        (pok_threads[CURRENT_THREAD(*new_partition)].state ==
         POK_STATE_RUNNABLE)) {
      elected = new_partition->thread_error;
      break;
    }
    if ((POK_SCHED_CURRENT_THREAD != IDLE_THREAD) &&
        (POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_main) &&
        (POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error)
#ifdef POK_HAS_FIFO_SCHEDULER
        && (!uses_fifo(POK_CURRENT_THREAD.partition) ||
            (POK_CURRENT_THREAD.state == POK_STATE_RUNNABLE &&
             POK_CURRENT_THREAD.partition == new_partition_id))
#endif
    ) {
      if (POK_CURRENT_THREAD.remaining_time_capacity > 0) {
        POK_CURRENT_THREAD.remaining_time_capacity =
            POK_CURRENT_THREAD.remaining_time_capacity - 1;
      } else if (POK_CURRENT_THREAD.time_capacity >
                 0) // Wait next activation only for thread
                    // with non-infinite capacity (could be
                    // infinite with value -1 <--> INFINITE_TIME_CAPACITY)
      {
        POK_CURRENT_THREAD.state = POK_STATE_WAIT_NEXT_ACTIVATION;
      }
    }
    elected = new_partition->sched_func(
        new_partition->thread_index_low, new_partition->thread_index_high,
        PREV_THREAD(*new_partition), CURRENT_THREAD(*new_partition));
#ifdef POK_NEEDS_INSTRUMENTATION
    if ((elected != IDLE_THREAD) && (elected != new_partition->thread_main)) {
      pok_instrumentation_running_task(elected);
    }
#endif

    break;

  default:
    elected = IDLE_THREAD;
    break;
  }

  // computed next thread's deadline
  if (pok_threads[POK_SCHED_CURRENT_THREAD].time_capacity > 0)
    pok_threads[elected].end_time =
        now + pok_threads[elected].remaining_time_capacity;

  return elected;
}

// Global scheduling with partition

uint8_t new_partition;

void pok_global_sched_thread(bool_t is_source_processor) {
  uint8_t elected_thread = pok_elect_thread(POK_SCHED_CURRENT_PARTITION);

  if (CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) !=
      elected_thread) {
    if (CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) !=
        IDLE_THREAD) {
      PREV_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) =
          CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]);
    }
    CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) =
        elected_thread;
  }
  pok_global_sched_context_switch(elected_thread, is_source_processor);
}
void pok_global_sched() {
  uint8_t elected_partition = POK_SCHED_CURRENT_PARTITION;
  elected_partition = pok_elect_partition();
  new_partition = elected_partition != POK_SCHED_CURRENT_PARTITION;
  POK_SCHED_CURRENT_PARTITION = elected_partition;

#ifdef POK_ARCH_X86
  if (multiprocessing_system) {
    start_rendezvous(&fence);
    pok_send_global_schedule_thread();
  }
#endif
  pok_global_sched_thread(TRUE);
}

void synchro_processors(const uint32_t elected_id, bool_t is_source_processor) {
#ifdef POK_ARCH_X86
  if (!is_source_processor) {
    join_rendezvous(&fence);
    join_rendezvous(&barr);
  } else {
    if (multiprocessing_system) {
      spin_wait_for_rendezvous(&fence, multiprocessing_system);
      if (new_partition) {
        pok_space_switch(POK_CURRENT_THREAD.partition,
                         pok_threads[elected_id].partition);
      }
      start_rendezvous(&barr);
      unblock_rendezvous(&fence);
      spin_wait_for_rendezvous(&barr, multiprocessing_system);
      unblock_rendezvous(&barr);
    } else if (new_partition) {
      pok_space_switch(POK_CURRENT_THREAD.partition,
                       pok_threads[elected_id].partition);
    }
  }
#else
  (void)is_source_processor;
#ifdef POK_ARCH_PPC
  if (elected_id != IDLE_THREAD)
#else
  if (new_partition)
#endif
    pok_space_switch(POK_CURRENT_THREAD.partition,
                     pok_threads[elected_id].partition);
#endif
}

/*
 * Context-switch function to switch from one thread to another
 * Rely on architecture-dependent functionnalities (must include arch.h)
 */
void pok_global_sched_context_switch(const uint32_t elected_id,
                                     bool_t is_source_processor) {
  uint32_t *current_sp;
  uint32_t new_sp;

  if (POK_SCHED_CURRENT_THREAD == elected_id) {
    synchro_processors(elected_id, is_source_processor);

    if (!is_source_processor)
      pok_end_ipi();

  } else {

#if defined(POK_ARCH_X86) && defined(POK_NEEDS_LOCKOBJECTS)

    // Check if every spin lock is unlocked before changing context
    assert(!spinlocks[pok_get_proc_id()]);

#endif

    current_sp = &POK_CURRENT_THREAD.sp;
    new_sp = pok_threads[elected_id].sp;

    synchro_processors(elected_id, is_source_processor);

    POK_SCHED_CURRENT_THREAD = elected_id;
    if (!is_source_processor)
      pok_end_ipi();
    pok_context_switch(current_sp, new_sp);
  }
}

// Local thread sched

void pok_sched_context_switch(const uint32_t elected_id,
                              bool_t is_source_processor) {
  uint32_t *current_sp;
  uint32_t new_sp;

  if (POK_SCHED_CURRENT_THREAD == elected_id) {
    if (!is_source_processor)
      pok_end_ipi();

  } else {

#if defined(POK_ARCH_X86) && defined(POK_NEEDS_LOCKOBJECTS)
    // Check if every spin lock is unlocked before changing context
    assert(!spinlocks[pok_get_proc_id()]);
#endif

    current_sp = &POK_CURRENT_THREAD.sp;
    new_sp = pok_threads[elected_id].sp;

#ifdef POK_ARCH_PPC
    /* Idle is not a partition context. Install the elected user's address
     * space before a local wakeup dispatches it. */
    if (elected_id != IDLE_THREAD)
      pok_space_switch(POK_CURRENT_THREAD.partition,
                       pok_threads[elected_id].partition);
#endif
    POK_SCHED_CURRENT_THREAD = elected_id;
    if (!is_source_processor)
      pok_end_ipi();
    pok_context_switch(current_sp, new_sp);
  }
}

static void pok_sched_dispatch_local(uint32_t elected_thread,
                                     bool_t is_source_processor) {
  if (CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) !=
      elected_thread) {
    if (CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) !=
        IDLE_THREAD) {
      PREV_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) =
          CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]);
    }
    CURRENT_THREAD(pok_partitions[POK_SCHED_CURRENT_PARTITION]) =
        elected_thread;
  }
  pok_sched_context_switch(elected_thread, is_source_processor);
}

void pok_sched_thread(bool_t is_source_processor) {
  pok_sched_dispatch_local(pok_elect_thread(POK_SCHED_CURRENT_PARTITION),
                           is_source_processor);
}

void pok_sched_yield_apex(void) {
  const pok_partition_t *part = &POK_CURRENT_PARTITION;
  const uint32_t current = POK_SCHED_CURRENT_THREAD;
  const uint8_t proc = pok_get_proc_id();
  uint32_t peer = IDLE_THREAD;
#ifdef POK_HAS_FIFO_SCHEDULER
  const bool_t fifo = uses_fifo(POK_SCHED_CURRENT_PARTITION);
#endif
  uint32_t id = current;
  do {
    if (++id == part->thread_index_high)
      id = part->thread_index_low;
    if (id == current)
      break;
    const pok_thread_t *candidate = &pok_threads[id];
    if (candidate->state != POK_STATE_RUNNABLE ||
        candidate->processor_affinity != proc ||
        candidate->priority != pok_threads[current].priority)
      continue;
#ifdef POK_HAS_FIFO_SCHEDULER
    if (fifo && peer != IDLE_THREAD &&
        !ready_before(candidate, &pok_threads[peer]))
      continue;
#endif
    peer = id;
#ifdef POK_HAS_FIFO_SCHEDULER
    if (fifo)
      continue;
#endif
    break;
  } while (TRUE);
  if (peer == IDLE_THREAD)
    return;
#ifdef POK_HAS_FIFO_SCHEDULER
  if (fifo) {
    pok_threads[current].ready_time = POK_GETTICK();
    pok_threads[current].ready_order = ++ready_order;
  }
#endif
  pok_sched_dispatch_local(peer, TRUE);
}

// Send local thread sched

void pok_threads_schedule_one_proc(uint8_t dest) {
  if (multiprocessing_system) {
    if (dest == pok_get_proc_id())
      pok_sched_thread(TRUE);
    else
      pok_send_schedule_thread(dest);
  } else {
    assert(!dest);
    pok_sched_thread(TRUE);
  }
}

void pok_threads_schedule_every_proc() {
  if (multiprocessing_system) {
    pok_send_schedule_thread_other_processors();
  }
  pok_sched_thread(TRUE);
}

#ifdef POK_NEEDS_SCHED_RMS
uint32_t pok_sched_part_rms(const uint32_t index_low, const uint32_t index_high,
                            const uint32_t __attribute__((unused)) prev_thread,
                            const uint32_t
                            __attribute__((unused)) current_thread) {
  uint32_t res;
  uint8_t current_proc = pok_get_proc_id();
#ifdef POK_SCHED_TRACE
  uint32_t from;
  from = prev_thread;
#endif

  res = index_low;

  do {
    res++;
    if (res >= index_high) {
      res = index_low;
    }
  } while ((res != index_low) &&
           ((pok_threads[res].state != POK_STATE_RUNNABLE) ||
            (pok_threads[res].processor_affinity != current_proc)));

  if ((res == index_low) &&
      ((pok_threads[res].state != POK_STATE_RUNNABLE) ||
       (pok_threads[res].processor_affinity != current_proc))) {
    res = IDLE_THREAD;
  }

#ifdef POK_SCHED_TRACE
  if (res != IDLE_THREAD || current_thread != IDLE_THREAD) {
    if (res == IDLE_THREAD) {
      printf("--- Scheduling processor: %hhd\n    scheduling idle thread\n\t\t",
             current_proc);
    } else {
      printf("--- Scheduling processor: %hhd\n    scheduling thread: %d {%lld} "
             "--- ",
             current_proc, res, pok_threads[res].period);
      from = index_low;
      while (from <= index_high) {
        if (pok_threads[from].state == POK_STATE_RUNNABLE &&
            pok_threads[from].processor_affinity == current_proc) {
          printf(" %d {%lld} ,", from, pok_threads[from].period);
        }
        from++;
      }
      printf(" are runnable; \n\t\t");
    }
    from = index_low;
    while (from <= index_high) {
      if (pok_threads[from].state != POK_STATE_RUNNABLE &&
          pok_threads[from].processor_affinity == current_proc) {
        printf(" %d (%s)", from, state_name(pok_threads[from].state));
      }
      from++;
    }
    printf(" are NOT runnable;\n");
  }
#endif

  return res;
}
#endif /* POK_NEEDS_SCHED_RMS */

#ifdef POK_NEEDS_SCHED_STATIC
uint32_t pok_sched_part_static(const uint32_t index_low,
                               const uint32_t index_high,
                               const uint32_t prev_thread,
                               const uint32_t current_thread) {
  uint32_t from = current_thread != IDLE_THREAD ? current_thread : prev_thread;
  int max_prio = -1;
  uint32_t max_thread = current_thread;
  uint8_t current_proc = pok_get_proc_id();

  if (prev_thread == IDLE_THREAD)
    from = index_low;

  uint32_t i = from;
  do {
    if (pok_threads[i].state == POK_STATE_RUNNABLE &&
        pok_threads[i].processor_affinity == current_proc &&
        pok_threads[i].priority > max_prio) {
      max_prio = pok_threads[i].priority;
      max_thread = i;
    }
    i++;
    if (i >= index_high) {
      i = index_low;
    }
  } while (i != from);

  uint32_t elected = max_prio >= 0 ? max_thread : IDLE_THREAD;

#ifdef POK_SCHED_TRACE
  if (elected != current_thread &&
      (elected != IDLE_THREAD || current_thread != IDLE_THREAD)) {
    uint32_t non_ready = 0;
    if (elected == IDLE_THREAD) {
      printf("--- Scheduling processor: %hhd\n    scheduling idle thread\n",
             current_proc);
      non_ready = index_high - index_low;
    } else {
      uint32_t first = 1;
      printf("--- Scheduling processor: %hhd\n    scheduling thread %d "
             "(priority "
             "%d)\n",
             current_proc, elected, pok_threads[elected].priority);
      for (uint32_t i = index_low; i < index_high; i++) {
        if (pok_threads[i].state == POK_STATE_RUNNABLE &&
            pok_threads[i].processor_affinity == current_proc) {
          if (i != elected) {
            printf("%s %d (%d)", first ? "    other ready: " : ",", i,
                   pok_threads[i].priority);
            first = 0;
          }
        } else {
          non_ready++;
        }
      }
      if (!first) {
        printf("\n");
      }
    }
    if (non_ready) {
      printf("    non-ready:");
      uint32_t first = 1;
      for (uint32_t i = index_low; i < index_high; i++) {
        if (pok_threads[i].state != POK_STATE_RUNNABLE &&
            pok_threads[i].processor_affinity == current_proc) {
          printf("%s %d (%d/%s)", first ? "" : ",", i, pok_threads[i].priority,
                 state_name(pok_threads[i].state));
          first = 0;
        }
      }
      printf("\n");
    }
  }
#endif
  return elected;
}
#endif // POK_NEEDS_SCHED_STATIC

uint32_t pok_sched_part_rr(const uint32_t index_low, const uint32_t index_high,
                           const uint32_t prev_thread,
                           const uint32_t current_thread) {
  uint32_t elected;
  uint32_t from;
  uint8_t current_proc = pok_get_proc_id();

  if (current_thread == IDLE_THREAD) {
    elected = (prev_thread != IDLE_THREAD) ? prev_thread : index_low;
  } else {
    elected = current_thread;
  }

  from = elected;

  if ((pok_threads[current_thread].remaining_time_capacity > 0 ||
       pok_threads[current_thread].time_capacity == INFINITE_TIME_VALUE) &&
      (pok_threads[current_thread].state == POK_STATE_RUNNABLE) &&
      (pok_threads[current_thread].processor_affinity == current_proc) &&
      current_thread != IDLE_THREAD) {
    return current_thread;
  }

  do {
    elected++;
    if (elected >= index_high) {
      elected = index_low;
    }
  } while ((elected != from) &&
           ((pok_threads[elected].state != POK_STATE_RUNNABLE) ||
            (pok_threads[elected].processor_affinity != current_proc)));

  if ((elected == from) &&
      ((pok_threads[elected].state != POK_STATE_RUNNABLE) ||
       (pok_threads[elected].processor_affinity != current_proc))) {
    elected = IDLE_THREAD;
  }

#ifdef POK_SCHED_TRACE
  if (elected != current_thread &&
      (elected != IDLE_THREAD || current_thread != IDLE_THREAD)) {
    printf("--- scheduling partition: %d, low:%d, high:%d\n",
           pok_current_partition, index_low, index_high);
    uint32_t non_ready = 0;
    if (elected == IDLE_THREAD) {
      printf("--- Scheduling processor: %hhd\n    scheduling idle thread\n",
             current_proc);
      non_ready = index_high - index_low;
    } else {
      uint32_t first = 1;
      printf("--- Scheduling processor: %hhd\n    scheduling thread %d "
             "(priority "
             "%d)\n",
             current_proc, elected, pok_threads[elected].priority);
      for (uint32_t i = index_low; i < index_high; i++) {
        if (pok_threads[i].state == POK_STATE_RUNNABLE &&
            pok_threads[i].processor_affinity == current_proc) {
          if (i != elected) {
            printf("%s %d (%d)", first ? "    other ready: " : ",", i,
                   pok_threads[i].priority);
            first = 0;
          } else
            printf("elected %d !!! \n", elected);
        } else {
          non_ready++;
        }
      }
      if (!first) {
        printf("\n");
      }
    }
    if (non_ready) {
      printf("    non-ready:");
      uint32_t first = 1;
      for (uint32_t i = index_low; i < index_high; i++) {
        if (pok_threads[i].state != POK_STATE_RUNNABLE &&
            pok_threads[i].processor_affinity == current_proc) {
          printf("%s %d (%d/%s)", first ? "" : ",", i, pok_threads[i].priority,
                 state_name(pok_threads[i].state));
          first = 0;
        }
      }
      printf("\n");
    }
  }
#endif
  return elected;
}

void pok_sched_unlock_thread(const uint32_t thread_id) {
#ifdef POK_HAS_FIFO_SCHEDULER
  pok_sched_make_ready(thread_id, POK_GETTICK());
#else
  pok_threads[thread_id].state = POK_STATE_RUNNABLE;
#endif
}

#if defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING) ||     \
    defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_THREAD_SLEEP) ||    \
    defined(POK_NEEDS_THREAD_SLEEP_UNTIL)
void pok_sched_lock_current_thread(void) {
  pok_threads[POK_SCHED_CURRENT_THREAD].state = POK_STATE_LOCK;
}

void pok_sched_lock_current_thread_timed(const uint64_t time) {
  pok_threads[POK_SCHED_CURRENT_THREAD].state = POK_STATE_WAITING;
  pok_threads[POK_SCHED_CURRENT_THREAD].wakeup_time = time;
}
#endif

void pok_sched_stop_self(void) {
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  POK_CURRENT_THREAD.apex_buffer_reserved = NULL;
  POK_CURRENT_THREAD.apex_buffer_copy = NULL;
  POK_CURRENT_THREAD.apex_buffer_publication = NULL;
  POK_CURRENT_THREAD.apex_buffer_ring = NULL;
#endif
  POK_CURRENT_THREAD.state = POK_STATE_STOPPED;
  pok_sched_thread(TRUE);
}

void pok_sched_stop_self_apex(void) {
  pok_partition_t *part = &POK_CURRENT_PARTITION;
  const uint8_t partition = POK_SCHED_CURRENT_PARTITION;
  if (part->thread_error != 0 &&
      part->thread_error == POK_SCHED_CURRENT_THREAD) {
    if (!part->apex_error_status_called && pok_error_pending(partition)) {
      pok_error_discard(partition);
      pok_partition_error(partition, POK_ERROR_KIND_ILLEGAL_REQUEST);
    }
#if POK_CONFIG_NB_PROCESSORS == 1
    if (part->mode == POK_PARTITION_MODE_NORMAL &&
        pok_error_pending(partition)) {
      pok_sched_stop_thread(part->thread_error);
      pok_sched_dispatch_local(IDLE_THREAD, TRUE);
      return;
    }
#endif
  }
  pok_sched_stop_self();
}

void pok_sched_stop_thread(const uint32_t tid) {
#if defined(POK_NEEDS_LOCKOBJECTS) && POK_CONFIG_NB_PROCESSORS == 1
  pok_threads[tid].apex_buffer_reserved = NULL;
  pok_threads[tid].apex_buffer_copy = NULL;
  pok_threads[tid].apex_buffer_publication = NULL;
  pok_threads[tid].apex_buffer_ring = NULL;
#endif
  pok_threads[tid].apex_start_pending = FALSE;
  pok_threads[tid].state = POK_STATE_STOPPED;
#if defined(POK_NEEDS_PORTS_QUEUEING) && POK_CONFIG_NB_PROCESSORS == 1
  pok_port_queueing_framed_cancel(tid);
#endif
}

void pok_sched_fault_thread(uint32_t tid) {
  pok_sched_stop_thread(tid);
  pok_threads[tid].state = POK_STATE_FAULTED;
}

#ifdef POK_NEEDS_DEPRECIATED
void pok_sched_lock_thread(const uint32_t thread_id) {
  pok_threads[thread_id].state = POK_STATE_LOCK;
}
#endif

static pok_ret_t finish_period(uint64_t next) {
  POK_CURRENT_THREAD.next_activation = next;
  POK_CURRENT_THREAD.state = POK_STATE_WAIT_NEXT_ACTIVATION;
  POK_CURRENT_THREAD.remaining_time_capacity = 0;
  pok_sched_thread(TRUE);
  return POK_ERRNO_OK;
}

pok_ret_t pok_sched_end_period_apex(void) {
  const pok_thread_t *thread = &POK_CURRENT_THREAD;
  uint64_t release;
  if (!pok_apex_period_next(POK_GETTICK(), thread->next_activation,
                            thread->period, thread->time_capacity, &release))
    return POK_ERRNO_EINVAL;
  return finish_period(release);
}

pok_ret_t pok_sched_end_period() {
  const uint64_t period = POK_CURRENT_THREAD.period;
  const uint64_t now = POK_GETTICK();
  const uint64_t next = POK_CURRENT_THREAD.next_activation;
  if (period != 0 && period != (uint64_t)INFINITE_TIME_VALUE && next < now) {
    /* Keep the original release grid, but don't replay missed releases. */
    const uint64_t overdue = now - next;
    return finish_period(now + (period - overdue % period));
  }
  return finish_period(next);
}

static void ready_error_handler(pok_partition_t *part) {
  const uint32_t id = part->thread_error;
  pok_thread_t *handler = &pok_threads[id];
  if (handler->state == POK_STATE_STOPPED) {
    part->apex_error_status_called = FALSE;
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__) ||         \
    defined(POK_CONFIG_SMALL_APEX_HANDLER_MASK)
    pok_space_context_init(
        handler->initial_context, handler->partition, (uint32_t)handler->entry,
        handler->processor_affinity, handler->init_stack_addr, 0xdead, 0xbeaf);
    handler->sp = handler->initial_context;
#endif
  }
  handler->priority = pok_sched_get_priority_max(0);
  handler->remaining_time_capacity = 1000;
  handler->period = 100;
  handler->next_activation = 0;
  pok_sched_unlock_thread(id);
}

void pok_sched_activate_error_thread(void) {
  pok_partition_t *part = &POK_CURRENT_PARTITION;
  if (part->thread_error != 0) {
    ready_error_handler(part);
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
    /* Keep local election on the active error handler. */
    CURRENT_THREAD(*part) = part->thread_error;
#endif
    pok_sched_context_switch(part->thread_error, TRUE);
  }
}

uint32_t pok_sched_get_current(uint32_t *thread_id) {
  if (KERNEL_THREAD == POK_SCHED_CURRENT_THREAD ||
      IDLE_THREAD == POK_SCHED_CURRENT_THREAD) {
    return POK_ERRNO_THREAD;
  }
  *thread_id = POK_SCHED_CURRENT_THREAD;
  return POK_ERRNO_OK;
}
