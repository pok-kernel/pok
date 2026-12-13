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

int main(void) {
  QUEUING_PORT_ID_TYPE port;
  RETURN_CODE_TYPE rc;
  unsigned next = LAB_IMAGE_BYTES;
  QUEUING_PORT_NAME_TYPE name = "updates_out";
  CREATE_QUEUING_PORT(name, LAB_BATCH_UPDATES * sizeof(uint32_t),
                      LAB_FIFO_DEPTH, SOURCE, FIFO, &port, &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    return 1;
  for (;;) {
    uint32_t updates[LAB_BATCH_UPDATES];
    unsigned count = 0;
    uint16_t events[LAB_BATCH_UPDATES];
    if (pok_syscall1((pok_syscall_id_t)LAB_RECEIVE, (uint32_t)events) !=
        POK_ERRNO_OK)
      return 1;
    while (count < LAB_BATCH_UPDATES && events[count] != LAB_RX_EMPTY) {
      updates[count] = lab_parse(&next, events[count]);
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
      return 1;
  }
}
