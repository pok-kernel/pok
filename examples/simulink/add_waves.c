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
#ifdef POK_LANGUAGE_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <types.h>

void add_waves(int i, int j) {
  printf("I receive %d and %d\n", i, j);
#ifdef POK_LANGUAGE_SMOKE_TEST
  static unsigned int received;
  if (++received == 3)
    pok_shutdown();
#endif
}
