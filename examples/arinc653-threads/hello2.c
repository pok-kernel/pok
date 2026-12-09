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
 *                                      Copyright (c) 2007-2025 POK team
 */

#include <libc/stdio.h>

#ifdef POK_ARINC653_THREADS_SMOKE_TEST
#include <core/shutdown.h>
#endif

void user_hello_part2(void) {
#ifdef POK_ARINC653_THREADS_SMOKE_TEST
  static unsigned int activations;
  printf("[smoke] part2 periodic activation %u\n", ++activations);
  if (activations == 2) {
    pok_shutdown();
  }
#else
  printf("Hello from part2\n");
#endif
}
