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

#ifdef POK_LOCAL_IPC_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
#include <types.h>

void user_receive(int t) {
  printf("Je recois la valeur %d\n", t);
#ifdef POK_LOCAL_IPC_SMOKE_TEST
  printf("[smoke] received %d\n", t);
  pok_shutdown();
#endif
}
