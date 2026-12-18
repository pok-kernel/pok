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

#include "rp2350.h"
#include <bsp.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define CLK_REF_CTRL REG32(0x40010030)
#define CLK_REF_DIV REG32(0x40010034)
#define CLK_REF_SELECTED REG32(0x40010038)
#define CLK_SYS_CTRL REG32(0x4001003c)
#define CLK_SYS_DIV REG32(0x40010040)
#define CLK_SYS_SELECTED REG32(0x40010044)
#define CLK_PERI_CTRL REG32(0x40010048)
#define CLK_PERI_DIV REG32(0x4001004c)
#define RESETS_SET REG32(0x40022000)
#define RESETS_CLR REG32(0x40023000)
#define RESET_DONE REG32(0x40020008)
#define GPIO_CTRL(n) REG32(0x40028004u + 8u * (n))
#define GPIO_PAD(n) REG32(0x40038004u + 4u * (n))
#define XOSC_CTRL REG32(0x40048000)
#define XOSC_STATUS REG32(0x40048004)
#define XOSC_STARTUP REG32(0x4004800c)
#define UART_DR REG32(0x40070000)
#define UART_FR REG32(0x40070018)
#define UART_IBRD REG32(0x40070024)
#define UART_FBRD REG32(0x40070028)
#define UART_LCR_H REG32(0x4007002c)
#define UART_CR REG32(0x40070030)
#define UART_BUSY (1u << 3)
#define UART_RX_EMPTY (1u << 4)
#define UART_TX_FULL (1u << 5)
#define UART_ENABLE 1u
#ifdef POK_ARCH_RISCV
#define WATCHDOG_CTRL REG32(0x400d8000u)
#define WATCHDOG_LOAD REG32(0x400d8004u)
#define WATCHDOG_SCRATCH(n) REG32(0x400d800cu + 4u * (n))
#define WATCHDOG_TICK_CTRL REG32(0x40108030u)
#define WATCHDOG_TICK_CYCLES REG32(0x40108034u)
#define SYSCFG_AUXCTRL_SET REG32(0x4000a014u)
#endif

pok_ret_t pok_bsp_init(void) {
  /* No PLL: use the Pico 2 crystal for both the core tick and UART.
   * Keep the ROM's QMI/XIP settings and leave core 1 parked. */
  XOSC_STARTUP = 47;    /* ~1 ms, in units of 256 crystal cycles. */
  XOSC_CTRL = 0xfabaa0; /* Enable, 1–15 MHz range. */
  while (!(XOSC_STATUS & (1u << 31)))
    ;
  CLK_REF_DIV = 1u << 16;
  CLK_REF_CTRL = 2; /* XOSC */
  while (CLK_REF_SELECTED != (1u << 2))
    ;
  CLK_SYS_DIV = 1u << 16;
  CLK_SYS_CTRL = 0; /* clk_ref */
  while (CLK_SYS_SELECTED != 1)
    ;
  CLK_PERI_CTRL = 0;
  CLK_PERI_DIV = 1u << 16;
  CLK_PERI_CTRL = 1u << 11; /* Enable, source clk_sys. */

  const uint32_t resets = (1u << 26) | (1u << 9) | (1u << 6);
  RESETS_SET = resets; /* UART0, PADS_BANK0, IO_BANK0 */
  RESETS_CLR = resets;
  while ((RESET_DONE & resets) != resets)
    ;

  const uint32_t divisor = (4u * RP2350_XOSC_HZ + 57600u) / 115200u;
  UART_IBRD = divisor / 64;
  UART_FBRD = divisor % 64;
  UART_LCR_H = (3u << 5) | (1u << 4); /* 8N1 with FIFO */
  UART_CR = (1u << 9) | (1u << 8) | UART_ENABLE;
  GPIO_CTRL(0) = 2;          /* UART0 TX */
  GPIO_CTRL(1) = 2;          /* UART0 RX */
  GPIO_PAD(0) &= ~(1u << 8); /* Remove pad isolation after mux setup. */
  GPIO_PAD(1) = (GPIO_PAD(1) & ~((1u << 8) | (1u << 2))) | (1u << 6) |
                (1u << 3); /* Enable input, pull up. */
  return POK_ERRNO_OK;
}

bool_t pok_cons_write(const char *s, size_t length) {
  if (!(UART_CR & UART_ENABLE))
    return FALSE;
  for (size_t i = 0; i < length; ++i) {
    while (UART_FR & UART_TX_FULL)
      ;
    UART_DR = (uint8_t)s[i];
  }
  return TRUE;
}

void pok_cons_get_char(char *c) {
  *c = UART_FR & UART_RX_EMPTY ? 0 : (char)UART_DR;
}

void pok_rp2350_bootsel(void) {
#ifdef POK_ARCH_RISCV
  /* The RP2350 ROM consumes a vectored watchdog request on reset.
   * See pico-bootrom-rp2350, s_varm_api_reboot. Use the native watchdog
   * path on Hazard3 rather than calling through the ROM Arm emulator. */
  const uint32_t magic = 0xb007c0d3u;
  WATCHDOG_CTRL = 0;
  WATCHDOG_SCRATCH(4) = 0;
  WATCHDOG_SCRATCH(2) = 2; /* Only expose the mass-storage interface. */
  WATCHDOG_SCRATCH(3) = 0; /* No USB activity GPIO. */
  WATCHDOG_SCRATCH(5) = magic ^ (0u - magic);
  WATCHDOG_SCRATCH(6) = 2;     /* BOOTSEL request type. */
  WATCHDOG_SCRATCH(7) = magic; /* Magic PC selects the request type. */
  WATCHDOG_SCRATCH(4) = magic;
  WATCHDOG_TICK_CYCLES = RP2350_XOSC_HZ / 1000000u;
  WATCHDOG_TICK_CTRL = 1;
  SYSCFG_AUXCTRL_SET = 1; /* Move clk_pow off clk_ref before reset. */
  WATCHDOG_LOAD = 20000;  /* Allow the 16-byte UART FIFO to drain. */
  WATCHDOG_CTRL = 1u << 30;
#else
  if (UART_CR & UART_ENABLE)
    while (UART_FR & UART_BUSY)
      ;
  /* Secure Arm Boot ROM table lookup at 0x16; request REBOOT ('RB'). */
  uint32_t lookup_addr;
  asm volatile("ldrh %0, [%1]" : "=r"(lookup_addr) : "r"(0x16u) : "memory");
  typedef uint32_t (*lookup_fn)(uint32_t, uint32_t);
  const uint32_t reboot_addr = ((lookup_fn)lookup_addr)(0x4252, 4);
  typedef int (*reboot_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
  const reboot_fn reboot = (reboot_fn)reboot_addr;
  if (reboot)
    reboot(2, 10, 2, 0); /* BOOTSEL with only the mass-storage interface. */
#endif
}
