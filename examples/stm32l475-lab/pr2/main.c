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
  QUEUING_PORT_NAME_TYPE name = "updates_in";
  CREATE_QUEUING_PORT(name, LAB_BATCH_UPDATES * sizeof(uint32_t),
                      LAB_FIFO_DEPTH, DESTINATION, FIFO, &port, &rc);
  if (rc != NO_ERROR && rc != NO_ACTION)
    return 1;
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
      return 1;
    if (pok_syscall2((pok_syscall_id_t)LAB_DISPLAY, (uint32_t)updates,
                     size / sizeof(updates[0])) != POK_ERRNO_OK)
      return 1;
  }
}
