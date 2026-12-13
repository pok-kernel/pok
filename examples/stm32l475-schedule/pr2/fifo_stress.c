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
#include <core/syscall.h>
#include <libc/stdio.h>

volatile uint32_t fifo_stress_received;
int main(void) {
  QUEUING_PORT_NAME_TYPE name = "updates_in";
  QUEUING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_QUEUING_PORT(name, 128, 32, DESTINATION, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  for (uint32_t seq = 0; seq < 8192; ++seq) {
    uint32_t payload[32];
    MESSAGE_SIZE_TYPE size;
    do {
      RECEIVE_QUEUING_MESSAGE(id, 0, (MESSAGE_ADDR_TYPE)payload, &size, &rc);
      if (rc == NOT_AVAILABLE)
        asm volatile("wfi");
    } while (rc == NOT_AVAILABLE);
    unsigned words = 1 + seq % 32;
    if (rc != NO_ERROR || size != (MESSAGE_SIZE_TYPE)(words * 4))
      return 2;
    for (unsigned i = 0; i < words; ++i)
      if (payload[i] != ((seq << 16) | (i ^ seq)))
        return 3;
    fifo_stress_received = seq + 1;
  }
  printf("[stress] verified 8192 messages in order\n");
  pok_syscall0(POK_SYSCALL_SHUTDOWN);
  for (;;)
    asm volatile("wfi");
}
