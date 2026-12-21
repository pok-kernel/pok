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

int main(void) {
  QUEUING_PORT_NAME_TYPE name = "dataout";
  QUEUING_PORT_ID_TYPE port;
  RETURN_CODE_TYPE rc;
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &port, &rc);
  if (rc == NO_ERROR) {
    APEX_BYTE frame[2] = {42, 43};
    SEND_QUEUING_MESSAGE(port, frame, sizeof(frame), 0, &rc);
  }
  for (;;)
    asm volatile("nop");
}
