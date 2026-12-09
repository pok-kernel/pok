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

#ifndef POK_LANGUAGE_SMOKE_TEST
int toto = 0;
#endif

void user_send(int *t) {
#ifdef POK_LANGUAGE_SMOKE_TEST
  // Use a steady input so host timing cannot change the expected result
  // if a producer release is skipped at a partition boundary.
  *t = 8;
  printf("I send value %d\n", *t);
#else
  *t = toto;
  printf("I send value %d\n", toto);
  toto++;
#endif
}
