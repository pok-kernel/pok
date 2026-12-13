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
  for (;;) {
    uint32_t updates[LAB_BATCH_UPDATES];
    MESSAGE_SIZE_TYPE size;
    RECEIVE_QUEUING_MESSAGE(port, 0, (MESSAGE_ADDR_TYPE)updates, &size, &rc);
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
    pok_ret_t res = pok_syscall2((pok_syscall_id_t)LAB_DISPLAY,
                                 (uint32_t)updates, size / sizeof(updates[0]));
    if (res != POK_ERRNO_OK)
      failed(3, res);
  }
}
