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
#include <arinc653/sampling.h>
#include <core/time.h>

static volatile uint32_t screensaver_fault[2];

static __attribute__((noreturn)) void failed(unsigned site, unsigned code) {
  screensaver_fault[0] = site;
  screensaver_fault[1] = code;
  for (;;)
    asm volatile("wfi" ::: "memory");
}

int main(void) {
  RETURN_CODE_TYPE rc;
  SAMPLING_PORT_ID_TYPE wave;
  SAMPLING_PORT_NAME_TYPE wave_name = "wave_out";
  CREATE_SAMPLING_PORT(wave_name, 1, SOURCE, LAB_WAVE_REFRESH_NS, &wave, &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    failed(1, rc);
  pok_time_t published = 0;
  unsigned started = 0;
  for (;;) {
    pok_time_t now;
    pok_ret_t res = pok_time_get(&now);
    if (res != POK_ERRNO_OK)
      failed(2, res);
    if (!started || now - published >= LAB_WAVE_STEP_NS) {
      uint8_t phase = (now / LAB_WAVE_STEP_NS) & LAB_WAVE_PHASE_MASK;
      WRITE_SAMPLING_MESSAGE(wave, (MESSAGE_ADDR_TYPE)&phase, sizeof(phase),
                             &rc);
      if (rc != NO_ERROR)
        failed(3, rc);
      published = now;
      started = 1;
    }
    asm volatile("wfi" ::: "memory");
  }
}
