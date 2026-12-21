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

#include <arinc653/partition.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

int main(void) {
  PARTITION_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&status, &rc);
  if (rc == NO_ERROR && status.NUM_ASSIGNED_CORES == 2)
    printf("SUCCESS!!!\n");
  else
    printf("Assigned-core count check failed\n");
  pok_shutdown();
}
