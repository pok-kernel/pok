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

#include <core/dependencies.h>
#include <libc/string.h>
#include <types.h>

#ifdef POK_CONFIG_NEEDS_FUNC_STREQ

int streq(char *s1, char *s2) {
  while (*s1 == *s2) {
    if (*s1 == '\0')
      return 1;
    ++s1;
    ++s2;
  }
  return 0;
}

#endif
