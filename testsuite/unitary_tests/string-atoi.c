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

#include <limits.h>

#include <libc/string.h>

int main(void) {
  if (atoi("42") != 42 || atoi(" 42") != 42 || atoi("\t\n\v\f\r+42") != 42)
    return 1;
  if (atoi("-42") != -42 || atoi("42ms") != 42 || atoi("12 34") != 12)
    return 2;
  if (atoi("") != 0 || atoi(" -") != 0 || atoi("+ 42") != 0 || atoi("x42") != 0)
    return 3;
#if INT_MAX == 2147483647
  if (atoi("-2147483648") != INT_MIN)
    return 4;
#endif
  return 0;
}
