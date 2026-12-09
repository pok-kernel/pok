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

#ifdef POK_PARTITIONS_THREADS_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
#include <libc/stdlib.h>

void user_hello_part2() {
#ifndef POK_PARTITIONS_THREADS_SMOKE_TEST
  int a;
  int b = 10;
  int c;

  for (c = 0; c < 65000; c++) {
    a = 0 + 1 * b;
    b = b + 1;

    b = b - 2;
    b = b + 1;
    a++;
  }

#endif

  uint8_t *alloc1 = malloc(1000);
  uint8_t *alloc2 = calloc(1000, 1);
#ifdef POK_PARTITIONS_THREADS_SMOKE_TEST
  if (alloc1 == NULL || alloc2 == NULL || alloc1 == alloc2) {
    printf("[smoke] allocation failed\n");
    pok_shutdown();
  }
  alloc1[999] = 0x5a;
  alloc2[999] = 0xa5;
  if (alloc1[999] != 0x5a || alloc2[999] != 0xa5) {
    printf("[smoke] allocation storage check failed\n");
    pok_shutdown();
  }
  free(alloc1);
  free(alloc2);
  printf("[smoke] partition 2 allocation checks passed\n");
  pok_shutdown();
#else
  printf("[PART2] First memory allocation, adress=0x%x\n", alloc1);
  printf("[PART2] Second memory allocation, adress=0x%x\n", alloc2);
  printf("[PART2] Hello World\n");
  free(alloc1);
  printf("[PART2] Deallocate first memory allocation\n");
  free(alloc2);
  printf("[PART2] Deallocate second memory allocation\n");
#endif
}
