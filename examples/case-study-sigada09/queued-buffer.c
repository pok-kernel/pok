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

#if defined(POK_SIGADA09_BUFFER_SMOKE_TEST) && defined(POK_NEEDS_SHUTDOWN)
#include <core/shutdown.h>
#endif

void user_queued_buffer_producer(sigada09__integer_i *produced_data) {
  static int produced = 0;
  (void)produced_data;
  printf("I produce data %d\n", produced);
  *produced_data = produced++;
}

void user_queued_buffer_consumer(sigada09__integer_i consumed_data) {
  printf("I consume data %d\n", consumed_data);
#ifdef POK_SIGADA09_BUFFER_SMOKE_TEST
  static unsigned int received;
  if (received < 2) {
    printf("[sigada09] buffer received %d\n", consumed_data);
    if (++received == 2) {
#ifdef POK_NEEDS_SHUTDOWN
      pok_shutdown();
#endif
    }
  }
#endif
}
