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

#include <core/apex-period-time.h>

int main(void) {
  const uint64_t limit = 0x7fffffffffffffffULL;
  uint64_t release = 0;
  if (!pok_apex_period_next(60, 70, 10, 5, &release) || release != 70)
    return 1;
  if (!pok_apex_period_next(58, 12, 10, 5, &release) || release != 62)
    return 2;
  if (!pok_apex_period_next(0, limit - 5, 10, 5, &release) ||
      release != limit - 5)
    return 3;
  if (pok_apex_period_next(0, limit - 5, 10, 6, &release) ||
      release != limit - 5)
    return 4;
  if (pok_apex_period_next(limit - 2, limit - 5, 10, 0, &release) ||
      release != limit - 5)
    return 5;
  if (!pok_apex_period_next(0, limit, 10, -1, &release) || release != limit)
    return 6;
  if (!pok_apex_time_add(limit - 1000, 1000, &release) || release != limit)
    return 7;
  if (pok_apex_time_add(limit - 1000, 1001, &release) || release != limit)
    return 8;
  if (pok_apex_time_add(limit + 1, 0, &release) || release != limit)
    return 9;
  const uint64_t slots[] = {2, 3, 5, 2};
  const uint8_t owners[] = {0, 1, 0, 1};
  const uint8_t starts[] = {0, 1, 1, 1};
  if (!pok_apex_next_processing_start(1, 12, slots, owners, starts, 4, 0,
                                      &release) ||
      release != 5)
    return 10;
  if (!pok_apex_next_processing_start(5, 12, slots, owners, starts, 4, 0,
                                      &release) ||
      release != 17)
    return 11;
  if (!pok_apex_next_processing_start(7, 12, slots, owners, starts, 4, 1,
                                      &release) ||
      release != 10)
    return 12;
  if (!pok_apex_next_processing_start(11, 12, slots, owners, starts, 4, 1,
                                      &release) ||
      release != 14)
    return 13;
  if (pok_apex_next_processing_start(11, 12, slots, owners, starts, 4, 2,
                                     &release) ||
      release != 14)
    return 14;
  if (pok_apex_next_processing_start(limit, 12, slots, owners, starts, 4, 1,
                                     &release) ||
      release != 14)
    return 15;
  return 0;
}
