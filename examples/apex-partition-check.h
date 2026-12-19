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

#ifndef POK_EXAMPLES_APEX_PARTITION_CHECK_H
#define POK_EXAMPLES_APEX_PARTITION_CHECK_H

#include <arinc653/partition.h>
#include <types.h>

static inline bool_t apex_first_partition_status(SYSTEM_TIME_TYPE duration) {
  PARTITION_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_PARTITION_STATUS(&status, &rc);
  return rc == NO_ERROR && status.IDENTIFIER == 0 &&
         status.PERIOD == 20000000 && status.DURATION == duration &&
         status.LOCK_LEVEL == 0;
}

#endif
