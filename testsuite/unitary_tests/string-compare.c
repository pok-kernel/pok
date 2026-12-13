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

#include <libc/string.h>

int main(void) {
  const char low[] = "a\x7f";
  const char high[] = "a\x80";

  if (strcmp(low, high) >= 0 || strcmp(high, low) <= 0 ||
      strcmp("a", high) >= 0 || strcmp(high, high) != 0)
    return 1;
  if (strncmp(low, high, 2) >= 0 || strncmp(high, low, 2) <= 0 ||
      strncmp("a", high, 2) >= 0 || strncmp(low, high, 1) != 0 ||
      strncmp(low, high, 0) != 0 || strncmp(high, high, 3) != 0)
    return 2;
  return 0;
}
