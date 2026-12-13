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
  if (!streq("buffer", "buffer") || !streq("", ""))
    return 1;
  if (streq("buffer", "buffer2") || streq("buffer2", "buffer"))
    return 2;
  if (streq("", "buffer") || streq("buffer", "") || streq("buffer", "Buffer"))
    return 3;
  return 0;
}
