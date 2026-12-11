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

#ifdef POK_CASE_STUDY_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
static int step = 0;

void user_receive(int t) {
  int d = (t + 1) % 3;
  printf("Step %d\n", step++);
  printf("Received value %d\n", t);
  if (d == 0)
    printf("Skipping computation: zero divisor\n");
  else
    printf("Computed value %d\n", t / d);
#ifdef POK_CASE_STUDY_SMOKE_TEST
  pok_shutdown();
#endif
}
