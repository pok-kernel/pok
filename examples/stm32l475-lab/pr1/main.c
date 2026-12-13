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

#include "../protocol.h"
#include <core/syscall.h>
#include <libc/stdio.h>

int main(void) {
  unsigned next = LAB_IMAGE_BYTES;
  uint32_t update = LAB_NO_UPDATE;
  uint16_t event;
  printf("[lab] USART1 38400 8N1; matrix ready after reset hold\n");
  for (;;) {
    if (pok_syscall2((pok_syscall_id_t)LAB_EXCHANGE, (uint32_t)&event,
                     update) != POK_ERRNO_OK)
      return 1;
    update = lab_parse(&next, event);
    /* SysTick wakes us even if RX arrives just before WFI. Drain bursts
     * without sleeping between bytes. */
    if (event == LAB_RX_EMPTY)
      asm volatile("wfi" ::: "memory");
  }
}
