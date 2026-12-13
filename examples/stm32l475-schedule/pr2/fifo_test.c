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
  QUEUING_PORT_NAME_TYPE name = "updates_in";
  QUEUING_PORT_ID_TYPE id, found;
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length;
  uint32_t value;
  CREATE_QUEUING_PORT(name, 4, 2, DESTINATION, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  GET_QUEUING_PORT_ID(name, &found, &rc);
  if (rc != NO_ERROR || found != id)
    return 2;
  RECEIVE_QUEUING_MESSAGE(id, 0, (MESSAGE_ADDR_TYPE)0, &length, &rc);
  if (rc != INVALID_PARAM)
    return 3;
  RECEIVE_QUEUING_MESSAGE(id, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != NO_ERROR || length != 4 || value != 0xaabbccdd)
    return 4;
  RECEIVE_QUEUING_MESSAGE(id, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != NO_ERROR || length != 4 || value != 0x11223344)
    return 5;
  RECEIVE_QUEUING_MESSAGE(id, 0, (MESSAGE_ADDR_TYPE)&value, &length, &rc);
  if (rc != NOT_AVAILABLE)
    return 6;
  printf("[fifo] destination order, pointer guard and empty queue passed\n");
  pok_syscall0(POK_SYSCALL_SHUTDOWN);
  return 7;
}
