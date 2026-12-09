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
#ifdef POK_DATA_ARRAYS_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
#include <types.h>

void user_receive(arraytest__buffer t) {
#ifdef POK_DATA_ARRAYS_SMOKE_TEST
  /* Ocarina invokes this callback with a zeroed buffer on an empty poll. */
  unsigned char nonzero = 0;
  for (size_t i = 0; i < sizeof(arraytest__buffer); ++i) {
    nonzero |= t[i];
  }
  if (nonzero == 0) {
    return;
  }
  if (t[8] != 0 || t[9] != 0) {
    printf("Received value: invalid array padding\n");
    pok_shutdown();
  }
#endif
  printf("Received value: %s\n", t);
#ifdef POK_DATA_ARRAYS_SMOKE_TEST
  static unsigned int received;
  if (++received == 3) {
    pok_shutdown();
  }
#endif
}
