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

#include <core/shutdown.h>
#include <core/time.h>
#include <libc/stdio.h>

int main(void) {
#ifdef POK_RESTART_TEST
  pok_time_t now;
  if (pok_time_gettick(&now) != POK_ERRNO_OK)
    return 1;
  if (now < 10000000) {
    printf("[hello] Before fault\n");
    asm volatile("udf #0");
    return 1;
  }
  printf("[hello] Restarted\n");
#else
  printf("[hello] Hello from POK\n");
#endif
  pok_shutdown();
  return 0;
}
