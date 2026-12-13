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

#include "protocol.h"
#include <stdint.h>

#define REG(addr) (*(volatile uint32_t *)(addr))
#define FLASH_ACR 0x40022000u
#define RCC 0x40021000u
#define PWR 0x40007000u
#define GPIOA 0x48000000u
#define GPIOB 0x48000400u
#define GPIOC 0x48000800u
#define TIM2 0x40000000u
#define USART1 0x40013800u
#define NVIC_ISER 0xe000e100u
#define NVIC_IPR ((volatile uint8_t *)0xe000e400u)
#define BIT(n) (1u << (n))

enum { TIM2_IRQ = 28, USART1_IRQ = 37, RX_MASK = 255 };
enum { UART_ERROR = 0xf, UART_RXNE = BIT(5) };

struct pin {
  uint32_t port;
  unsigned bit;
};

static const struct pin rows[] = {
    {GPIOB, 2}, {GPIOA, 15}, {GPIOA, 2}, {GPIOA, 7},
    {GPIOA, 6}, {GPIOA, 5},  {GPIOB, 0}, {GPIOA, 3},
};

static const struct pin reset = {GPIOC, 3}, latch = {GPIOC, 4},
                        bank = {GPIOC, 5}, clock_pin = {GPIOB, 1},
                        serial_data = {GPIOA, 4};
static uint8_t images[2][LAB_IMAGE_BYTES];
static volatile uint32_t front_index, frame_ready;
static unsigned filled;

unsigned pok_lab_frame_pending(void) { return frame_ready; }
static uint16_t rx[RX_MASK + 1];
static volatile unsigned head, tail, overflow, link_active;
static volatile struct {
  unsigned received, ore, other, full, discarded, peak, updates, digest;
  unsigned wire_digest, drained, drain_digest;
} uart_stats;
enum { TIM2_TICK_NS = 500, TIM2_TICK_HZ = 2000000 };
_Static_assert(POK_CONFIG_STM32_TIM2_PERIOD_NS % TIM2_TICK_NS == 0,
               "TIM2 period must be a whole number of timer ticks");
static unsigned reset_rows = 1u + 99999999u / POK_CONFIG_STM32_TIM2_PERIOD_NS;
static volatile unsigned display_state;
static unsigned row, phase, saver;

static inline void pin_write(struct pin pin, unsigned high) {
  REG(pin.port + 0x18) = BIT(pin.bit + (high ? 0 : 16));
}

static void output(struct pin pin, unsigned initial) {
  const unsigned shift = 2 * pin.bit;
  pin_write(pin, initial);
  REG(pin.port + 8) |= 3u << shift; /* very high speed */
  REG(pin.port) = (REG(pin.port) & ~(3u << shift)) | (1u << shift);
}

static inline void clock_bit(void) {
  pin_write(clock_pin, 1);
  asm volatile(".rept %c0\n\tnop\n\t.endr" ::"i"(LAB_CORE_HZ / 4000000)
               : "memory");
  pin_write(clock_pin, 0);
}

static void blank_rows(void) {
  for (unsigned i = 0; i < 8; ++i)
    pin_write(rows[i], 0);
  /* Allow the row transistors to turn off before changing the PWM data.
   * Wait at least 4 us after the last GPIO write. */
  asm volatile(".rept %c0\n\tnop\n\t.endr" ::"i"(LAB_CORE_HZ / 250000)
               : "memory");
}

static void send_byte(uint8_t byte) {
  /* Fixed DM163 pins: use one BSRR write per data bit, without a branch
   * or a variable bit position. Keep the existing SCK high-time delay. */
  for (unsigned i = 0; i < 8; ++i) {
    unsigned high = (byte >> 7) & 1u;
    REG(GPIOA + 0x18) = (high << 4) | ((high ^ 1u) << 20);
    clock_bit();
    byte <<= 1;
  }
}

void pok_lab_usart1_irq(void) {
  const unsigned status = REG(USART1 + 0x1c);
  if (!(status & (UART_ERROR | UART_RXNE)))
    return;
  const uint16_t byte = status & UART_RXNE ? REG(USART1 + 0x24) : 0;
  if (status & UART_RXNE) {
    ++uart_stats.received;
    uart_stats.wire_digest = (uart_stats.wire_digest ^ byte) * 16777619u;
  }
  uart_stats.ore += !!(status & BIT(3));
  uart_stats.other += !!(status & (UART_ERROR & ~BIT(3)));
  if (status & UART_ERROR)
    REG(USART1 + 0x20) = status & UART_ERROR;
  const unsigned next = (head + 1) & RX_MASK;
  if (next == tail) {
    ++uart_stats.full;
    overflow = 1;
  } else {
    unsigned used = (next - tail) & RX_MASK;
    if (used > uart_stats.peak)
      uart_stats.peak = used;
    rx[head] = status & UART_ERROR ? LAB_RX_ERROR : byte;
    head = next;
  }
}

void pok_lab_link(unsigned active, unsigned next_phase) {
  /* Called by SVC. Publish both fields together for the scan interrupt. */
  display_state = (next_phase << 1) | active;
}

void pok_lab_display(uint32_t update) {
  if (update) {
    ++uart_stats.updates;
    uart_stats.digest = (uart_stats.digest ^ update) * 16777619u;
    const unsigned index = update >> 8;
    if (index == 1)
      filled = 0;
    else if (!filled || index != filled + 1) {
      filled = 0;
      return;
    }
    images[front_index ^ 1u][filled++] = (uint8_t)update;
    if (filled == LAB_IMAGE_BYTES) {
      filled = 0;
      asm volatile("" ::: "memory");
      frame_ready = 1;
    }
  }
}

void pok_lab_receive(uint16_t events[LAB_BATCH_UPDATES]) {
  if (frame_ready) {
    events[0] = LAB_RX_EMPTY;
    return;
  }
  /* Bound the atomic drain to one batch. */
  uint32_t primask;
  asm volatile("mrs %0, primask; cpsid i" : "=r"(primask)::"memory");
  unsigned count = 0;
  if (overflow) {
    overflow = 0;
    uart_stats.discarded += (head - tail) & RX_MASK;
    tail = head;
    events[count++] = LAB_RX_ERROR;
  }
  while (count < LAB_BATCH_UPDATES && tail != head) {
    events[count++] = rx[tail];
    tail = (tail + 1) & RX_MASK;
  }
  asm volatile("msr primask, %0" ::"r"(primask) : "memory");
  for (unsigned i = 0; i < count; ++i) {
    ++uart_stats.drained;
    uart_stats.drain_digest = (uart_stats.drain_digest ^ events[i]) * 16777619u;
  }
  if (count < LAB_BATCH_UPDATES)
    events[count] = LAB_RX_EMPTY;
}

void pok_lab_tim2_irq(void) {
  REG(TIM2 + 0x10) = 0;

  const unsigned state = display_state;
  const unsigned idle = !(state & 1u);

  if (reset_rows) {
    if (--reset_rows == 0) {
      pin_write(reset, 1);
      pin_write(bank, 0);
      pin_write(serial_data, 1);
      for (unsigned bit = 0; bit < 144; ++bit)
        clock_bit();
      pin_write(latch, 0);
    }
    return;
  }

  if (row == 0) {
    if (frame_ready) {
      front_index ^= 1u;
      frame_ready = 0;
    }
    link_active = !idle;
    saver = idle;
    if (saver)
      phase = state >> 1;
  }
  /* Shift while the previous row is still lit, then blank it before the
   * latch edge so the updated PWM values never illuminate the old row. */
  pin_write(bank, 1);
  pin_write(latch, 1);
  for (unsigned i = LAB_ROW_BYTES; i-- > 0;)
    send_byte(saver ? lab_saver_byte(phase, row, i)
                    : images[front_index][row * LAB_ROW_BYTES + i]);
  blank_rows();
  pin_write(latch, 0);
  pin_write(rows[row], 1);
  row = (row + 1) & 7u;
}

static void clock_init(void) {
  /* Reset SYSCLK is 4 MHz MSI, with undivided AHB/APB clocks. Select
   * voltage range 1 and four flash wait states before switching to PLLR. */
  REG(RCC + 0x58) |= BIT(28); /* PWREN */
  (void)REG(RCC + 0x58);
  REG(PWR) = (REG(PWR) & ~(3u << 9)) | BIT(9);
  while (REG(PWR + 0x14) & BIT(10)) /* VOSF */
    ;
  REG(FLASH_ACR) = (REG(FLASH_ACR) & ~7u) | 4u;
  while ((REG(FLASH_ACR) & 7u) != 4u)
    ;

  /* MSI range 6 (4 MHz) / PLLM=1 * PLLN=40 / PLLR=2 = 80 MHz. */
  REG(RCC) = (REG(RCC) & ~(15u << 4)) | (6u << 4) | BIT(3);
  while (!(REG(RCC) & BIT(1))) /* MSIRDY */
    ;
  REG(RCC + 0x0c) = 1u | (40u << 8) | BIT(24); /* MSI, PLLREN */
  REG(RCC) |= BIT(24);                         /* PLLON */
  while (!(REG(RCC) & BIT(25)))                /* PLLRDY */
    ;
  REG(RCC + 8) = (REG(RCC + 8) & ~3u) | 3u;
  while ((REG(RCC + 8) & (3u << 2)) != (3u << 2)) /* SWS=PLL */
    ;
}

void pok_lab_init(void) {
  clock_init();
  REG(RCC + 0x4c) |= 7u;      /* GPIO A, B and C */
  REG(RCC + 0x58) |= BIT(0);  /* TIM2 */
  REG(RCC + 0x60) |= BIT(14); /* USART1 */
  (void)REG(RCC + 0x60);      /* allow peripheral clocks to settle */
  output(reset, 0);
  output(latch, 1);
  output(bank, 1);
  output(clock_pin, 0);
  output(serial_data, 0);
  for (unsigned i = 0; i < 8; ++i)
    output(rows[i], 0);

  /* USART1 RX on PB7 (AF7), 38400 8N1, USART1SEL=PCLK2. */
  REG(RCC + 0x88) &= ~3u;
  REG(GPIOB + 0x20) = (REG(GPIOB + 0x20) & ~(15u << 28)) | (7u << 28);
  REG(GPIOB + 0x0c) = (REG(GPIOB + 0x0c) & ~(3u << 14)) | (1u << 14);
  REG(GPIOB) = (REG(GPIOB) & ~(3u << 14)) | (2u << 14);
  REG(USART1) = 0;
  REG(USART1 + 4) = 0;
  REG(USART1 + 8) = BIT(0); /* EIE */
  REG(USART1 + 0x0c) = (LAB_CORE_HZ + 19200) / 38400;

  REG(TIM2 + 0x28) = LAB_CORE_HZ / TIM2_TICK_HZ - 1;
  REG(TIM2 + 0x2c) = POK_CONFIG_STM32_TIM2_PERIOD_NS / TIM2_TICK_NS - 1;
  REG(TIM2 + 0x14) = 1; /* load the prescaler */
  REG(TIM2 + 0x10) = 0;
  REG(TIM2 + 0x0c) = 1; /* update IRQ */

  /* Keep the synchronous call at the same priority as USART1 so the
   * serial IRQ cannot interrupt its exception entry or return. A thread
   * can issue SVC only while neither SysTick nor TIM2 is active. */
  REG(0xe000ed1c) = 0;           /* SVC */
  REG(0xe000ed20) = 0x10000000u; /* SysTick */
  NVIC_IPR[TIM2_IRQ] = 0x10;
  NVIC_IPR[USART1_IRQ] = 0;
  REG(NVIC_ISER) = BIT(TIM2_IRQ);
  REG(NVIC_ISER + 4) = BIT(USART1_IRQ - 32);
  REG(USART1) = BIT(5) | BIT(2) | BIT(0); /* RXNEIE, RE, UE */
  REG(TIM2) = 1;
}
