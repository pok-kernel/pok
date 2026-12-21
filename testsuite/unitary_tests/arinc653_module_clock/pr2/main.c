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
#include <core/shutdown.h>
#include <libc/stdio.h>

int main(void) {
  pok_time_t before;
  if (pok_time_gettick(&before) != POK_ERRNO_OK || before < 40000000 ||
      before >= 80000000 || !apex_clock_matches_native(before))
    printf("[apex-clock] Second partition did not inherit module time\n");
  else
    printf("[apex-clock] Second partition read the same module clock\n");
#if !defined(__powerpc__) && !defined(__sparc__)
  pok_shutdown();
#endif
  for (;;)
    ;
}
