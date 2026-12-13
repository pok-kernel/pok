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

#ifndef POK_ARM_SAMPLING_ABI_H
#define POK_ARM_SAMPLING_ABI_H

#include <types.h>

enum { ARM_SAMPLING_SVC = 711 };
enum arm_sampling_op {
  SAMPLING_CREATE,
  SAMPLING_WRITE,
  SAMPLING_READ,
  SAMPLING_ID,
  SAMPLING_STATUS
};
struct arm_sampling_request {
  uint32_t id, address, length, validity, direction;
  uint64_t refresh;
};
struct arm_sampling_status {
  uint64_t refresh;
  uint32_t size, direction, valid, reserved;
};

#endif
