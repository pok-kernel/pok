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

#ifdef POK_CONFIG_NEEDS_FUNC_ATOI

int atoi(const char *str) {
  while (*str == ' ' || (*str >= '\t' && *str <= '\r'))
    str++;

  int negative = *str == '-';
  if (*str == '+' || *str == '-')
    str++;

  int res = 0;
  // Accumulate negatively so that INT_MIN is representable.
  while (*str >= '0' && *str <= '9')
    res = res * 10 - (*str++ - '0');

  return negative ? res : -res;
}

#endif
