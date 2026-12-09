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

#ifdef POK_EXCEPTIONS_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
#include <types.h>

#ifdef POK_EXCEPTIONS_SMOKE_TEST
int __real_main(void);

int __wrap_main(void) {
  printf("[smoke] receiver initialization\n");
  return __real_main();
}
#endif

void user_receive(int t) {
  printf("P2T1: Receive value %d\n", t);
  if (t == 2) {
#ifdef POK_EXCEPTIONS_SMOKE_TEST
    printf("[smoke] triggering divide error\n");
#endif
    // Emit a real x86 divide fault, not C division by zero (undefined
    // behavior).
#if defined(POK_ARCH_X86)
    int quotient;
    int remainder;
    asm volatile("cltd; idivl %[zero]"
                 : "=&a"(quotient), "=&d"(remainder)
                 : "0"(t), [zero] "r"(0)
                 : "cc");
#else
    volatile int divisor = 0;
    t /= divisor;
#endif
#ifdef POK_EXCEPTIONS_SMOKE_TEST
    printf("[smoke] divide unexpectedly returned\n");
    pok_shutdown();
#endif
  }
  printf("P1T2: Value computed %d\n", t);
#ifdef POK_EXCEPTIONS_SMOKE_TEST
  if (t == 3) {
    printf("[smoke] receiver resumed\n");
    pok_shutdown();
  }
#endif
}
