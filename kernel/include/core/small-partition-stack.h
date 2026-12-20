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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_CORE_SMALL_PARTITION_STACK_H
#define POK_CORE_SMALL_PARTITION_STACK_H

#include <core/partition.h>

/* Keep in sync with the generator's per-partition linker reservation. */
static inline uint32_t
pok_small_partition_stack_size(const pok_partition_t *part) {
  const uint32_t budget = part->nthreads > 4 ? 12288u : 8192u;
  /* Keep every stack boundary aligned, including on RV32. */
  return (budget / part->nthreads) & ~15u;
}

#endif
