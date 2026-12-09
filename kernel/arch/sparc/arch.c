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
 */

#include "psr.h"
#include "space.h"
#include "sparc_conf.h"
#include "syscalls.h"
#include "traps.h"
#include <core/partition.h>
#include <errno.h>
#include <types.h>

/**
 * Initialize all SPARC managers (traps, syscalls, space).
 */
pok_ret_t pok_arch_init() {
  traps_init();
  psr_disable_interupt();
  psr_enable_traps();

  pok_arch_space_init();
  pok_syscalls_init();

  return (POK_ERRNO_OK);
}

pok_ret_t pok_arch_preempt_disable() {
  psr_disable_interupt();

  return (POK_ERRNO_OK);
}

pok_ret_t pok_arch_preempt_enable() {
  psr_enable_interupt();

  return (POK_ERRNO_OK);
}

pok_ret_t pok_arch_idle() {
  while (1) {
    /* Leon3 Only ? */
    asm volatile("wr %g0, %asr19");
  }

  return (POK_ERRNO_OK);
}

/**
 * Attach the handler to the given trap number (vector).
 * @see pok_sparc_isr
 */
pok_ret_t pok_arch_event_register(uint8_t vector, void (*handler)(void)) {
  if (pok_sparc_isr[vector] == NULL) {
    pok_sparc_isr[vector] = handler;
    return (POK_ERRNO_OK);
  } else {
    return (POK_ERRNO_UNAVAILABLE);
  }
}

/**
 * Compute the stack adress for the given thread.
 */
uint32_t pok_thread_stack_addr(const uint8_t partition_id,
                               const uint32_t local_thread_id) {
  return pok_partitions[partition_id].size -
         (local_thread_id * POK_USER_STACK_SIZE);
}
/* The LEON3 backend supports one processor and has no interprocessor IRQs. */
uint8_t multiprocessing_system;

uint8_t pok_get_proc_id(void) { return 0; }

void pok_end_ipi(void) {}

void pok_send_schedule_thread(uint8_t dest) { (void)dest; }

void pok_send_schedule_thread_other_processors(void) {}

void pok_division_by_zero_error(void) { __builtin_trap(); }

void pok_shutdown(void) {
  pok_arch_preempt_disable();
  for (;;)
    ;
}
