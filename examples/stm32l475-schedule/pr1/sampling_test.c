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

#include <arinc653/sampling.h>
#include <core/time.h>

int main(void) {
  SAMPLING_PORT_NAME_TYPE name = "updates_out";
  SAMPLING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_SAMPLING_PORT(name, 4, SOURCE, 100000000, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
#ifdef POK_SAMPLING_SOURCE_FIRST_TEST
  uint32_t early = 0;
  WRITE_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&early, sizeof(early), &rc);
  if (rc != NO_ERROR)
    return 5;
#endif

  /* All fixture deployments have a 10 ms major frame. Leave a receiver
   * window for creation and the empty check before publishing the sample. */
  pok_time_t start, now;
  if (pok_time_gettick(&start) != POK_ERRNO_OK)
    return 6;
  do {
    if (pok_time_gettick(&now) != POK_ERRNO_OK)
      return 6;
  } while (now - start < 20000000);

  for (uint32_t value = 1; value <= 2; ++value) {
    WRITE_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
    if (rc != NO_ERROR)
      return 2;
  }
  APEX_BYTE oversized[260] = {0x5a};
  WRITE_SAMPLING_MESSAGE(id, oversized, sizeof(oversized), &rc);
  if (rc != INVALID_CONFIG)
    return 3;
  WRITE_SAMPLING_MESSAGE(id, oversized, 0, &rc);
  if (rc != INVALID_PARAM)
    return 4;
  for (;;)
#ifdef __riscv
    asm volatile("nop");
#else
    asm volatile("wfi");
#endif
}
