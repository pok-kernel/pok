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

#include "activity.h"
#include <core/partition.h>
#include <core/thread.h>
#include <libc/stdio.h>

int main(void) {
  uint32_t tid;
  pok_thread_attr_t attr = {.priority = 42, .entry = pinger_job};

  pok_ret_t ret = init_channel();
  if (ret != POK_ERRNO_OK) {
    printf("Channel creation failed: %d\n", ret);
    return 1;
  }
  if (pok_thread_create(&tid, &attr) != POK_ERRNO_OK) {
    printf("Thread creation failed\n");
    return 1;
  }
  attr.priority = 41;
  attr.entry = pingme_job;
  if (pok_thread_create(&tid, &attr) != POK_ERRNO_OK) {
    printf("Thread creation failed\n");
    return 1;
  }

  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
