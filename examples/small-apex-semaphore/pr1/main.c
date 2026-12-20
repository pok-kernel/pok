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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include <arinc653/semaphore.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_arinc653_semaphores_names[] = {"test"};

int main(void) {
  SEMAPHORE_NAME_TYPE name = "test";
  SEMAPHORE_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  WAIT_SEMAPHORE(0, 0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  SIGNAL_SEMAPHORE(0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CREATE_SEMAPHORE(name, 2, 1, FIFO, &id, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ACTION)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ERROR)
    return 1;
  WAIT_SEMAPHORE(id, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  printf("[semaphore] nonblocking checks passed\n");
  pok_shutdown();
  return 1;
}
