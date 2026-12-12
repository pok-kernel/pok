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

#ifdef POK_PARTITIONS_SCHEDULING_SMOKE_TEST
#include <core/time.h>
#endif

static void hello(unsigned int task) {
#ifdef POK_PARTITIONS_SCHEDULING_SMOKE_TEST
  pok_time_t now;
  if (pok_time_get(&now) != POK_ERRNO_OK) {
    printf("[schedule] clock read failed\n");
    return;
  }
  printf("[schedule] 1 %u %u\n", task,
         (unsigned int)(now / pok_time_milliseconds(1)));
#else
  printf("P1: Task %u\n", task);
#endif
}

void user_hello_part1t1(void) { hello(1); }

void user_hello_part1t2(void) { hello(2); }
