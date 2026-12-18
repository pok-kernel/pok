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

#include <bsp.h>

/* CI-only I/O: AN521 has neither the RP2350 clock block nor its boot ROM.
 * The scheduler, exception handlers, MPU, linker layout and partitions
 * are unchanged. Only the privileged kernel uses semihosting. */
pok_ret_t pok_bsp_init(void) { return POK_ERRNO_OK; }

bool_t pok_cons_write(const char *s, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    register uint32_t op asm("r0") = 3; /* SYS_WRITEC */
    register const char *byte asm("r1") = s + i;
    asm volatile("bkpt 0xab" : "+r"(op) : "r"(byte) : "memory");
  }
  return TRUE;
}

void pok_cons_get_char(char *c) { *c = 0; }
