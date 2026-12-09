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

#ifdef POK_LOCAL_IPC_SMOKE_TEST
/* Use values that cannot fit in the old, incorrect uint8_t callback. */
static int toto = 256;
#else
static int toto = 0;
#endif

void user_send(int *t) {
  *t = toto;
  printf("J'envoie la valeur %d\n", toto);
  toto++;
}
