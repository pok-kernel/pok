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
#include <types.h>

void user_receive_temperature(int t) {
  printf("Receive temperature %d\n", t);
#ifdef POK_CASE_STUDY_SMOKE_TEST
  pok_shutdown();
#endif
}
