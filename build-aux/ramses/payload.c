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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include "user.h"

#include <core/shutdown.h>
#include <libc/stdio.h>

void user_send(pingpong__integer *value) {
  static pingpong__integer next;
  *value = next++;
}

void user_receive(pingpong__integer value) {
  static int expected;
  printf("Receive value %d\n", value);
  if (value != expected || ++expected == 3)
    pok_shutdown();
}
