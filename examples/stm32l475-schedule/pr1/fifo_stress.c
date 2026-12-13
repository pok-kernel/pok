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

#include <arinc653/queueing.h>
#include <libc/stdio.h>

volatile uint32_t fifo_stress_full;
int main(void) {
  QUEUING_PORT_NAME_TYPE name = "updates_out";
  QUEUING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  unsigned full = 0;
  CREATE_QUEUING_PORT(name, 128, 32, SOURCE, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  for (uint32_t seq = 0; seq < 8192; ++seq) {
    uint32_t payload[32];
    unsigned words = 1 + seq % 32;
    for (unsigned i = 0; i < words; ++i)
      payload[i] = (seq << 16) | (i ^ seq);
    do {
      SEND_QUEUING_MESSAGE(id, (MESSAGE_ADDR_TYPE)payload, words * 4, 0, &rc);
      if (rc == NOT_AVAILABLE) {
        ++full;
        asm volatile("wfi");
      }
    } while (rc == NOT_AVAILABLE);
    if (rc != NO_ERROR)
      return 2;
  }
  fifo_stress_full = full;
  printf("[stress] sent 8192, full retries %u\n", full);
  for (;;)
    asm volatile("wfi");
}
