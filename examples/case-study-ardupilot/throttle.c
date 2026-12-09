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

#include <gtypes.h>
#include <libc/stdio.h>

void throttle_simulation(int speed) {
  printf("[THROTTLE] received speed=%d\n", speed);
#ifdef POK_ARDUPILOT_SMOKE_TEST
  static int reported;
  if (!reported && speed == 45) {
    printf("[smoke] Throttle received speed 45\n");
    reported = 1;
  }
#endif
}
