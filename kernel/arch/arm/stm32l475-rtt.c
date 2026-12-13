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

/* SEGGER RTT wire layout on a 32-bit target. This is a POK implementation,
 * not SEGGER library code. The debug host only advances read_offset. */
struct rtt_up {
  const char *name;
  char *buffer;
  uint32_t size;
  uint32_t write_offset;
  uint32_t read_offset;
  uint32_t flags;
};

static char rtt_buffer[1024];
static volatile bool_t writer_active;
static volatile struct {
  char id[16];
  uint32_t up_count;
  uint32_t down_count;
  struct rtt_up up;
} _SEGGER_RTT __attribute__((aligned(4)));
_Static_assert(sizeof(_SEGGER_RTT) == 48, "RTT control block layout");

static void rtt_barrier(void) { asm volatile("dmb" ::: "memory"); }

pok_ret_t pok_bsp_init(void) {
  _SEGGER_RTT.up_count = 1;
  _SEGGER_RTT.up.name = "Terminal";
  _SEGGER_RTT.up.buffer = rtt_buffer;
  _SEGGER_RTT.up.size = sizeof(rtt_buffer);
  /* Advertise the block only after the descriptor is initialized. Publish
   * the leading byte last; keep the signature out of the flash image. */
  const char tail[] = "EGGER RTT";
  for (size_t i = 0; i < sizeof(tail) - 1; ++i)
    _SEGGER_RTT.id[i + 1] = tail[i];
  rtt_barrier();
  _SEGGER_RTT.id[0] = 'S';
  return POK_ERRNO_OK;
}

bool_t pok_cons_write(const char *s, size_t length) {
  if (_SEGGER_RTT.id[0] != 'S')
    return FALSE;

  /* Mask interrupts only while acquiring the single-core writer flag.
   * An interrupt or nested fault that finds it held drops its output;
   * waiting here could deadlock the writer it interrupted. */
  uint32_t primask;
  asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
  const bool_t busy = writer_active;
  writer_active = TRUE;
  asm volatile("msr primask, %0" ::"r"(primask) : "memory");
  if (busy)
    return TRUE;

  /* Copy at most one ARM console syscall's worth, even for kernel callers. */
  uint32_t wr = _SEGGER_RTT.up.write_offset;
  const uint32_t rd = _SEGGER_RTT.up.read_offset;
  if (rd < sizeof(rtt_buffer)) {
    const uint32_t mask = sizeof(rtt_buffer) - 1;
    const uint32_t free = (rd - wr - 1u) & mask;
    if (length > 128)
      length = 128;
    if (length > free)
      length = free;
    for (size_t i = 0; i < length; ++i) {
      rtt_buffer[wr] = s[i];
      wr = (wr + 1u) & mask;
    }
    rtt_barrier();
    _SEGGER_RTT.up.write_offset = wr;
  }
  rtt_barrier();
  writer_active = FALSE;
  /* Like a successful UART write at the API boundary, except output is
   * best-effort: a full debugger ring is not a syscall error. */
  return TRUE;
}

void pok_cons_get_char(char *c) { *c = 0; }
