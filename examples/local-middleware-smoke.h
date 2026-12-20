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
 *                                      Copyright (c) 2007-2026 POK team
 */

#ifndef POK_LOCAL_MIDDLEWARE_SMOKE_H
#define POK_LOCAL_MIDDLEWARE_SMOKE_H

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#include <core/shutdown.h>
#include <libc/stdio.h>

static inline void smoke_check(int condition, const char *description) {
  if (!condition) {
    printf("[local] FAILED: %s\n", description);
#if defined(__powerpc__) || defined(__sparc__)
    for (;;)
      ;
#else
    pok_shutdown();
#endif
  }
}
#endif

#endif
