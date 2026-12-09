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

#ifdef POK_HETEROGENEOUS_SMOKE_TEST
#include <core/shutdown.h>

static unsigned int seen;

static void report(unsigned int task) {
  if (seen & task)
    return;
  seen |= task;
  printf("P2: Task %d\n", task);
  if (seen == 3)
    pok_shutdown();
}
#else
static void report(unsigned int task) { printf("P2: Task %d\n", task); }
#endif

void user_hello_part2t1(void) { report(1); }
void user_hello_part2t2(void) { report(2); }
