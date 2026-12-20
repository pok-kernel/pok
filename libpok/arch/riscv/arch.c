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
 *                                      Copyright (c) 2026 POK team
 */

#include <arch.h>
#include <core/syscall.h>

void pok_arch_idle(void) {
  for (;;)
    asm volatile("wfi");
}

void pok_division_by_zero_error(void) {
#ifdef POK_NEEDS_ARINC653_NUMERIC_FAULT
  pok_syscall2(POK_SYSCALL_ERROR_SOFTWARE_DIVIDE, 0, 0);
#endif
  __builtin_trap();
}
