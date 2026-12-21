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

#include "../../apex-clock-check.h"
#include <libc/stdio.h>

int main(void) {
  pok_time_t before;
  do {
    if (pok_time_gettick(&before) != POK_ERRNO_OK) {
      printf("[apex-clock] First partition could not read the clock\n");
      return 1;
    }
  } while (before < 15000000);
  if (before >= 40000000 || !apex_clock_matches_native(before)) {
    printf("[apex-clock] First partition did not read its module window\n");
    return 1;
  }
  printf("[apex-clock] First partition read the module clock\n");
  for (;;)
    ;
}
