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
#include <types.h>

int toto = 0;

void user_send_temperature(int *t) {
#ifdef POK_CASE_STUDY_SMOKE_TEST
  /* The first polling slot can see the latest of several samples. */
  *t = 42;
#else
  *t = toto;
#endif
  printf("Send temperature %d\n", *t);
  toto++;
}
