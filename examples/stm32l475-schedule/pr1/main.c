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
  pok_time_t now;
  printf("[schedule] A\n");
  /* Keep A runnable; the kernel must preempt it to run B, then resume A. */
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return 1;
  } while (now < 21000000);
  printf("[schedule] A resumed\n");
  pok_shutdown();
  return 0;
}
