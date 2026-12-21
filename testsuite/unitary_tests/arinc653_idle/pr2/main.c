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

#include <core/shutdown.h>
#include <core/time.h>
#include <libc/stdio.h>

int main(void) {
  pok_time_t now;
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK) {
      printf("[apex-idle] FAILED: clock unavailable\n");
      for (;;)
        ;
    }
  } while (now < 65000000);
  printf("[apex-idle] Peer ran beyond a subsequent idle window\n");
#if !defined(__powerpc__) && !defined(__sparc__)
  pok_shutdown();
#endif
  for (;;)
    ;
}
