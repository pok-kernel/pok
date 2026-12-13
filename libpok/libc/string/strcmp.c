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

#ifdef POK_CONFIG_NEEDS_FUNC_STRCMP

__attribute__((weak)) int strcmp(const char *s1, const char *s2) {
  const unsigned char *a = (const unsigned char *)s1;
  const unsigned char *b = (const unsigned char *)s2;

  while (*a != 0 && *a == *b) {
    ++a;
    ++b;
  }
  return (*a > *b) - (*a < *b);
}

#endif

#ifdef POK_CONFIG_NEEDS_FUNC_STRNCMP

__attribute__((weak)) int strncmp(const char *s1, const char *s2, size_t size) {
  const unsigned char *a = (const unsigned char *)s1;
  const unsigned char *b = (const unsigned char *)s2;

  for (size_t i = 0; i < size; ++i) {
    if (a[i] != b[i])
      return (a[i] > b[i]) - (a[i] < b[i]);
    if (a[i] == 0)
      break;
  }
  return 0;
}

#endif
