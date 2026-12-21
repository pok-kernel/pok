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
 * @file
 * @author Fabien Chouteau
 * @brief  Traps management.
 */

#include <core/debug.h>
#include <core/error.h>
#include <core/lockobj.h>
#include <core/partition.h>
#include <core/sched.h>
#include <core/thread.h>
#include <errno.h>
#include <libc.h>
#include <types.h>

#include "context_offset.h"
#include "sparc_conf.h"
#include "thread.h"
#include "traps.h"

/**
 * Interrupt subroutine table.
 */
sparc_traps_handler pok_sparc_isr[256];

/**
 * Initialize ISR table.
 * @see pok_sparc_isr
 */
pok_ret_t traps_init(void) {
  memset((unsigned char *)pok_sparc_isr, 0x0, sizeof(pok_sparc_isr));
  return POK_ERRNO_OK;
}

/**
 * Function called by interrupt pre-handler.
 * Call the correct handler for the given trap number.
 * @param trap_nb The number of the current trap. (cf SPARC V8 Manual, page 76)
 * @param stack_pointer Adress of the interrupted stack.
 * @see pok_arch_sp
 */
void trap_handler(unsigned int pc, unsigned int npc, unsigned int psr,
                  unsigned int trap_nb, unsigned int restore_counter,
                  unsigned int stack_pointer) {
  (void)restore_counter;

  pok_arch_sp = stack_pointer;

  if (trap_nb == 0x2a &&
      POK_SCHED_CURRENT_PARTITION < POK_CONFIG_NB_PARTITIONS &&
      pc - SPARC_PARTITION_BASE_VADDR < SPARC_PARTITION_SIZE &&
      POK_SCHED_CURRENT_THREAD >= POK_CURRENT_PARTITION.thread_index_low &&
      POK_SCHED_CURRENT_THREAD < POK_CURRENT_PARTITION.thread_index_high &&
      POK_CURRENT_PARTITION.thread_error != 0 &&
      POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error) {
    pok_error_declare(POK_ERROR_KIND_NUMERIC_ERROR);
    pok_sched_fault_thread(POK_SCHED_CURRENT_THREAD);
    pok_sched_activate_error_thread();
  } else if (pok_sparc_isr[trap_nb] != NULL) {
    pok_sparc_isr[trap_nb]();
  } else {
#ifdef POK_NEEDS_DEBUG
    printf("[KERNEL] [ERROR] Unhandled trap: 0x%x %%PSR=%x %%PC=%x %%nPC=%x "
           "%%sp=0x%x\n",
           trap_nb, psr, pc, npc, stack_pointer);
    printf("%%psr : impl:0x%x ver:%x nzvc:%u%u%u%u EC:%u EF:%u PIL:0x%x S:%u "
           "PS:%u ET:%u CWP:%u\n\r",
           (psr >> 28) & 0xF, (psr >> 24) & 0xF, (psr >> 23) & 0x1,
           (psr >> 22) & 0x1c, (psr >> 21) & 0x1, (psr >> 20) & 0x1,
           (psr >> 23) & 0x1, (psr >> 12) & 0x1, (psr >> 8) & 0xF,
           (psr >> 7) & 0x1, (psr >> 6) & 0x1, (psr >> 5) & 0x1, psr & 0xF);
#else
    (void)psr;
    (void)npc;
    (void)pc;
#endif
    POK_FATAL("Unhandled trap");
  }
#if (defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_PORTS_QUEUEING)) &&   \
    POK_CONFIG_NB_PROCESSORS == 1
  const uint32_t elected = POK_SCHED_CURRENT_THREAD;
#ifdef POK_NEEDS_LOCKOBJECTS
  if (pok_threads[elected].apex_sem_pending) {
    const pok_ret_t result = pok_lockobj_complete_apex_sem_wait(elected);
    *(uint32_t *)(pok_arch_sp - I0_OFFSET) = result;
  }
#endif
  if (pok_threads[elected].apex_event_pending) {
    const bool_t retry = pok_threads[elected].apex_framed_queue_pending;
    const pok_ret_t result = pok_lockobj_complete_apex_event_wait(elected);
    *(uint32_t *)(pok_arch_sp - I0_OFFSET) =
        retry && result == POK_ERRNO_OK ? POK_ERRNO_QUEUE_RETRY : result;
  }
#endif
}
