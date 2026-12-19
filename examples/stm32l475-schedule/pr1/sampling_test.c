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

int main(void) {
  SAMPLING_PORT_NAME_TYPE name = "updates_out";
  SAMPLING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_SAMPLING_PORT(name, 4, SOURCE, 100000000, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  for (uint32_t value = 1; value <= 2; ++value) {
    WRITE_SAMPLING_MESSAGE(id, (MESSAGE_ADDR_TYPE)&value, sizeof(value), &rc);
    if (rc != NO_ERROR)
      return 2;
  }
  for (;;)
#ifdef __riscv
    asm volatile("nop");
#else
    asm volatile("wfi");
#endif
}
