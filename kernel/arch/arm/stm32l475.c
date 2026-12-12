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

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define RCC_AHB2ENR REG32(0x4002104c)
#define RCC_APB2ENR REG32(0x40021060)
#define GPIOB_MODER REG32(0x48000400)
#define GPIOB_AFRL REG32(0x48000420)
#define USART1_CR1 REG32(0x40013800)
#define USART1_BRR REG32(0x4001380c)
#define USART1_ISR REG32(0x4001381c)
#define USART1_RDR REG32(0x40013824)
#define USART1_TDR REG32(0x40013828)

pok_ret_t pok_bsp_init(void) {
  RCC_AHB2ENR |= 1u << 1;
  RCC_APB2ENR |= 1u << 14;
  /* Board virtual COM port: USART1 TX PB6, RX PB7, alternate function 7. */
  GPIOB_AFRL = (GPIOB_AFRL & ~(0xffu << 24)) | (0x77u << 24);
  GPIOB_MODER = (GPIOB_MODER & ~(0xfu << 12)) | (0xau << 12);
  USART1_BRR = 35; /* 4 MHz reset clock, 115200 baud */
  USART1_CR1 = (1u << 3) | (1u << 2) | 1u;
  return POK_ERRNO_OK;
}

bool_t pok_cons_write(const char *s, size_t length) {
  if (!(USART1_CR1 & 1u))
    return FALSE;
  for (size_t i = 0; i < length; ++i) {
    while (!(USART1_ISR & (1u << 7)))
      ;
    USART1_TDR = (uint8_t)s[i];
  }
  return TRUE;
}

void pok_cons_get_char(char *c) {
  *c = USART1_ISR & (1u << 5) ? (char)USART1_RDR : 0;
}
