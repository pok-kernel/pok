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

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "updates_out";
  QUEUING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  QUEUING_PORT_STATUS_TYPE status;
  uint32_t first = 0xaabbccdd, second = 0x11223344;
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  SEND_QUEUING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&first, 4, 0, &rc);
  if (rc != NO_ERROR)
    return 2;
  SEND_QUEUING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&second, 4, 0, &rc);
  if (rc != NO_ERROR)
    return 3;
  SEND_QUEUING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&first, 4, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 4;
  SEND_QUEUING_MESSAGE(id + 1, (MESSAGE_ADDR_TYPE)&first, 4, 0, &rc);
  if (rc != INVALID_PARAM)
    return 5;
  GET_QUEUING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.NB_MESSAGE != 2 || status.MAX_NB_MESSAGE != 2)
    return 6;
  printf("[fifo] source full and wrong endpoint rejected\n");
  for (;;)
    asm volatile("wfi");
}
