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

#ifndef __POK_SPINLOCK_H__
#define __POK_SPINLOCK_H__

#include <assert.h>

typedef unsigned char pok_spinlock_t;

static inline void pok_sparc_spin_lock(volatile pok_spinlock_t *lock) {
  unsigned int previous;
  do {
    asm volatile("ldstub [%1], %0" : "=r"(previous) : "r"(lock) : "memory");
  } while (previous != 0);
}

static inline void pok_sparc_spin_unlock(volatile pok_spinlock_t *lock) {
  assert(*lock);
  asm volatile("" ::: "memory");
  *lock = 0;
}

#define SPIN_LOCK(spin) pok_sparc_spin_lock(&(spin))
#define SPIN_UNLOCK(spin) pok_sparc_spin_unlock(&(spin))
#define IS_LOCK(spin) ((spin) != 0)

#endif /* !__POK_SPINLOCK_H__ */
