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

#ifdef POK_ARDUPILOT_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <gtypes.h>
#include <libc/stdio.h>

void yaw_simulation(int angle) {
  printf("[YAW] received angle %d\n", angle);
#ifdef POK_ARDUPILOT_SMOKE_TEST
  printf("[smoke] Yaw received a valid sample\n");
  pok_shutdown();
#endif
}
