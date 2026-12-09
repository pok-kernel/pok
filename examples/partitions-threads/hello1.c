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

void user_hello_part1() {
#ifdef POK_PARTITIONS_THREADS_SMOKE_TEST
  static int reported;
  if (!reported) {
    printf("[smoke] partition 1 ran\n");
    reported = 1;
  }
#else
  printf("[PART1] Hello World\n");
#endif
}
