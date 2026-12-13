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
#include <arinc653/queueing.h>
#include <arinc653/sampling.h>
#include <core/syscall.h>

static volatile uint32_t destination_stats[4];

static __attribute__((noreturn)) void failed(unsigned site, unsigned code) {
  destination_stats[2] = site;
  destination_stats[3] = code;
  for (;;)
    asm volatile("wfi" ::: "memory");
}

int main(void) {
  QUEUING_PORT_ID_TYPE port;
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_NAME_TYPE name = "updates_in";
  CREATE_QUEUING_PORT(name, LAB_BATCH_UPDATES * sizeof(uint32_t),
                      LAB_FIFO_DEPTH, DESTINATION, FIFO, &port, &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    failed(1, rc);
  SAMPLING_PORT_ID_TYPE link;
  SAMPLING_PORT_NAME_TYPE link_name = "link_in";
  CREATE_SAMPLING_PORT(link_name, 1, DESTINATION, LAB_LINK_REFRESH_NS, &link,
                       &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    failed(4, rc);
  SAMPLING_PORT_ID_TYPE wave;
  SAMPLING_PORT_NAME_TYPE wave_name = "wave_in";
  CREATE_SAMPLING_PORT(wave_name, 1, DESTINATION, LAB_WAVE_REFRESH_NS, &wave,
                       &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    failed(7, rc);
  unsigned phase = 0, last_phase = 0;
  unsigned last_active = 2; /* Publish even after a partition restart. */
  for (;;) {
    uint32_t updates[LAB_BATCH_UPDATES];
    MESSAGE_SIZE_TYPE size;
    RECEIVE_QUEUING_MESSAGE(port, 0, (MESSAGE_ADDR_TYPE)updates, &size, &rc);
    RETURN_CODE_TYPE link_rc;
    MESSAGE_SIZE_TYPE link_size;
    VALIDITY_TYPE validity;
    uint8_t status;
    READ_SAMPLING_MESSAGE(link, (MESSAGE_ADDR_TYPE)&status, &link_size,
                          &validity, &link_rc);
    if (link_rc != NO_ERROR && link_rc != NO_ACTION)
      failed(5, link_rc);
    unsigned active = link_rc == NO_ERROR && validity == VALID &&
                      link_size == 1 && status == 1;
    if (!active && rc == NOT_AVAILABLE) {
      uint8_t next_phase;
      MESSAGE_SIZE_TYPE phase_size;
      RETURN_CODE_TYPE wave_rc;
      READ_SAMPLING_MESSAGE(wave, (MESSAGE_ADDR_TYPE)&next_phase, &phase_size,
                            &validity, &wave_rc);
      if (wave_rc != NO_ERROR && wave_rc != NO_ACTION)
        failed(8, wave_rc);
      /* Keep the last phase (initially zero) if the publisher stops. */
      if (wave_rc == NO_ERROR && validity == VALID && phase_size == 1 &&
          next_phase <= LAB_WAVE_PHASE_MASK)
        phase = next_phase;
    }
    if (active != last_active || phase != last_phase) {
      pok_ret_t res = pok_syscall2((pok_syscall_id_t)LAB_LINK, active, phase);
      if (res != POK_ERRNO_OK)
        failed(6, res);
      last_active = active;
      last_phase = phase;
    }
    if (rc == NOT_AVAILABLE) {
      asm volatile("wfi" ::: "memory");
      continue;
    }
    if (rc != NO_ERROR || size <= 0 ||
        size > (MESSAGE_SIZE_TYPE)sizeof(updates) || size % sizeof(updates[0]))
      failed(2, (rc << 24) | (size & 0xffffff));
    for (unsigned i = 0; i < size / sizeof(updates[0]); ++i) {
      ++destination_stats[0];
      destination_stats[1] = (destination_stats[1] ^ updates[i]) * 16777619u;
    }
    unsigned first = 0, count = size / sizeof(updates[0]);
    while (first < count) {
      unsigned end = first + 1;
      while (end < count && (updates[end - 1] >> 8) != LAB_IMAGE_BYTES)
        ++end;
      pok_ret_t res;
      do {
        res = pok_syscall2((pok_syscall_id_t)LAB_DISPLAY,
                           (uint32_t)(updates + first), end - first);
        if (res == POK_ERRNO_UNAVAILABLE)
          asm volatile("wfi" ::: "memory");
      } while (res == POK_ERRNO_UNAVAILABLE);
      if (res != POK_ERRNO_OK)
        failed(3, res);
      first = end;
    }
  }
}
