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

static int check_copy(const char *src, size_t count, const char *expected) {
  char dst[] = "xxxxx";

  return strncpy(dst, src, count) == dst &&
         memcmp(dst, expected, sizeof(dst)) == 0;
}

int main(void) {
  if (!check_copy("A", 4, "A\0\0\0x"))
    return 1;
  if (!check_copy("", 4, "\0\0\0\0x"))
    return 2;
  if (!check_copy("ABCD", 4, "ABCDx") || !check_copy("ABCDE", 4, "ABCDx"))
    return 3;
  if (!check_copy("A", 0, "xxxxx"))
    return 4;
  return 0;
}
