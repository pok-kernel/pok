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
#include <core/syscall.h>

static volatile uint32_t source_stats[4];

static __attribute__((noreturn)) void failed(unsigned site, unsigned code) {
  source_stats[2] = site;
  source_stats[3] = code;
  for (;;)
    asm volatile("wfi" ::: "memory");
}

int main(void) {
  QUEUING_PORT_ID_TYPE port;
  RETURN_CODE_TYPE rc;
  unsigned next = LAB_IMAGE_BYTES;
  QUEUING_PORT_NAME_TYPE name = "updates_out";
  CREATE_QUEUING_PORT(name, LAB_BATCH_UPDATES * sizeof(uint32_t),
                      LAB_FIFO_DEPTH, SOURCE, FIFO, &port, &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    failed(1, rc);
  for (;;) {
    uint32_t updates[LAB_BATCH_UPDATES];
    unsigned count = 0;
    uint16_t events[LAB_BATCH_UPDATES];
    pok_ret_t res =
        pok_syscall1((pok_syscall_id_t)LAB_RECEIVE, (uint32_t)events);
    if (res != POK_ERRNO_OK)
      failed(2, res);
    while (count < LAB_BATCH_UPDATES && events[count] != LAB_RX_EMPTY) {
      updates[count] = lab_parse(&next, events[count]);
      ++source_stats[0];
      source_stats[1] = (source_stats[1] ^ updates[count]) * 16777619u;
      ++count;
    }
    if (!count) {
      asm volatile("wfi" ::: "memory");
      continue;
    }
    /* Keep this batch until accepted. If the RX ring overflows meanwhile,
     * LAB_RX_ERROR puts the parser back into marker search. */
    do {
      SEND_QUEUING_MESSAGE(port, (MESSAGE_ADDR_TYPE)updates,
                           count * sizeof(updates[0]), 0, &rc);
      if (rc == NOT_AVAILABLE)
        asm volatile("wfi" ::: "memory");
    } while (rc == NOT_AVAILABLE);
    if (rc != NO_ERROR)
      failed(3, rc);
  }
}
