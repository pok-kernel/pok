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

#ifndef POK_SMALL_PARTITION_SEMAPHORE_H
#define POK_SMALL_PARTITION_SEMAPHORE_H
#ifdef POK_CONFIG_SMALL_SEMAPHORE_MASK
#include <core/lockobj.h>
#include <core/small-partition-worker.h>
#include <core/time.h>
#include <errno.h>
#include <libc.h>

extern pok_lockobj_t pok_partitions_lockobjs[POK_CONFIG_NB_LOCKOBJECTS + 1];

static inline bool_t pok_small_semaphore_pending_peer(uint8_t pid,
                                                      uint32_t arity,
                                                      uint32_t tid,
                                                      uint32_t op) {
  const pok_partition_t *part = &pok_partitions[pid];
  return (POK_CONFIG_SMALL_SEMAPHORE_MASK & (1u << pid)) && arity == 2 &&
         op == 1 && tid >= part->thread_index_low &&
         tid - part->thread_index_low < part->thread_index &&
         tid != POK_SCHED_CURRENT_THREAD && tid != part->thread_main &&
         tid != part->thread_error && pok_threads[tid].apex_sem_pending;
}

#endif
#endif
