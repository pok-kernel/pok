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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include <core/error.h>
#include <core/partition.h>
#include <libc.h>

void pok_partition_error(uint8_t partition, uint32_t error) {
  if (partition == 0 && error == POK_ERROR_KIND_ILLEGAL_REQUEST &&
      pok_partitions[partition].mode != POK_PARTITION_MODE_NORMAL)
    printf("[apex-start-overflow] HM received ILLEGAL_REQUEST before NORMAL\n");
  else
    printf("[apex-start-overflow] Unexpected health-monitor event\n");
}
