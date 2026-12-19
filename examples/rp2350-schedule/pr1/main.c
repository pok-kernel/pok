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

#include "../../apex-partition-check.h"
#include <arinc653/time.h>
#include <core/time.h>
#include <libc/stdio.h>

int main(void) {
  pok_time_t now;
  printf("[rp2350] A\n");
  /* Remain runnable across B's slot, then confirm that A was resumed. */
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return 1;
  } while (now < 21000000);
  if (!apex_first_partition_status(10000000)) {
    printf("Unexpected APEX partition status\n");
    return 1;
  }
  SYSTEM_TIME_TYPE apex_now;
  RETURN_CODE_TYPE rc;
  pok_time_t after;
  GET_TIME(&apex_now, &rc);
  if (rc != NO_ERROR || apex_now < 0 ||
      pok_time_gettick(&after) != POK_ERRNO_OK || (pok_time_t)apex_now < now ||
      (pok_time_t)apex_now > after) {
    printf("[rp2350] APEX GET_TIME disagrees with the native clock\n");
    return 1;
  }
  printf("[rp2350] A resumed\n");
  for (;;)
    asm volatile("nop");
}
