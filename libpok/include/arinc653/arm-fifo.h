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

#ifndef POK_ARM_FIFO_ABI_H
#define POK_ARM_FIFO_ABI_H

#include <types.h>

enum { ARM_FIFO_SVC = 710 };
enum arm_fifo_op {
  FIFO_CREATE,
  FIFO_SEND,
  FIFO_RECV,
  FIFO_ID,
  FIFO_STATUS,
  FIFO_CLEAR
};
enum arm_fifo_rc {
  FIFO_OK = 0,
  FIFO_NO_ACTION = 1,
  FIFO_NOT_AVAILABLE = 2,
  FIFO_INVALID_PARAM = 3,
  FIFO_INVALID_CONFIG = 4,
  FIFO_INVALID_MODE = 5,
  FIFO_TIMED_OUT = 6
};

struct arm_fifo_request {
  uint32_t id, address, length, depth, direction, discipline;
};
struct arm_fifo_status {
  int32_t count, depth, size, direction, waiting;
};

#endif
