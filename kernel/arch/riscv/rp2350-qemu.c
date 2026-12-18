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

/* QEMU virt's 16550 UART and SiFive test finisher. */
#define UART ((volatile uint8_t *)0x10000000u)

pok_ret_t pok_bsp_init(void) { return POK_ERRNO_OK; }

bool_t pok_cons_write(const char *s, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    while (!(UART[5] & (1u << 5)))
      ;
    UART[0] = (uint8_t)s[i];
  }
  return TRUE;
}

void pok_cons_get_char(char *c) { *c = 0; }

void pok_rp2350_bootsel(void) { *(volatile uint32_t *)0x100000u = 0x5555; }
