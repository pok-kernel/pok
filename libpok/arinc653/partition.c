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

#ifdef POK_NEEDS_ARINC653_PARTITION

#include <arinc653/partition.h>
#include <arinc653/types.h>

#include <core/partition.h>

#include <errno.h>

void GET_PARTITION_STATUS(PARTITION_STATUS_TYPE *partition_status,
                          RETURN_CODE_TYPE *return_code) {
  uint8_t id;
  uint64_t period;
  uint64_t duration;
  uint32_t lock_level, assigned_cores;
  pok_partition_mode_t mode;
  START_CONDITION_TYPE start;
  *return_code = INVALID_CONFIG;
  if (pok_current_partition_get_id(&id) != POK_ERRNO_OK ||
      pok_current_partition_get_period(&period) != POK_ERRNO_OK ||
      pok_current_partition_get_duration(&duration) != POK_ERRNO_OK ||
      pok_current_partition_get_lock_level(&lock_level) != POK_ERRNO_OK ||
      pok_current_partition_get_operating_mode(&mode) != POK_ERRNO_OK ||
      pok_current_partition_get_start_condition(&start) != POK_ERRNO_OK ||
      pok_current_partition_get_assigned_cores(&assigned_cores) != POK_ERRNO_OK)
    return;

  OPERATING_MODE_TYPE apex_mode;
  switch (mode) {
  case POK_PARTITION_MODE_IDLE:
    apex_mode = IDLE;
    break;
  case POK_PARTITION_MODE_INIT_COLD:
    apex_mode = COLD_START;
    break;
  case POK_PARTITION_MODE_INIT_WARM:
    apex_mode = WARM_START;
    break;
  case POK_PARTITION_MODE_NORMAL:
    apex_mode = NORMAL;
    break;
  default:
    return;
  }

  *partition_status = (PARTITION_STATUS_TYPE){
      .PERIOD = period,
      .DURATION = duration,
      .IDENTIFIER = id,
      .LOCK_LEVEL = lock_level,
      .OPERATING_MODE = apex_mode,
      .START_CONDITION = start,
      .NUM_ASSIGNED_CORES = assigned_cores,
  };
  *return_code = NO_ERROR;
}

void SET_PARTITION_MODE(OPERATING_MODE_TYPE operating_mode,
                        RETURN_CODE_TYPE *return_code) {
  pok_partition_mode_t core_mode;
  pok_ret_t core_ret;
  pok_partition_mode_t current_mode;

  switch (operating_mode) {
  case IDLE:
    core_mode = POK_PARTITION_MODE_IDLE;
    break;

  case NORMAL:
    core_mode = POK_PARTITION_MODE_NORMAL;
    break;

  case COLD_START:
    core_mode = POK_PARTITION_MODE_INIT_COLD;
    break;

  case WARM_START:
    core_mode = POK_PARTITION_MODE_INIT_WARM;
    break;

  default:
    *return_code = INVALID_PARAM;
    return;
  }

  if (pok_current_partition_get_operating_mode(&current_mode) != POK_ERRNO_OK) {
    *return_code = INVALID_MODE;
    return;
  }
  if (core_mode == POK_PARTITION_MODE_NORMAL && current_mode == core_mode) {
    *return_code = NO_ACTION;
    return;
  }
  if (current_mode == POK_PARTITION_MODE_INIT_COLD &&
      core_mode == POK_PARTITION_MODE_INIT_WARM) {
    *return_code = INVALID_MODE;
    return;
  }
  core_ret = pok_partition_set_mode(core_mode);
  *return_code = core_ret == POK_ERRNO_OK ? NO_ERROR : INVALID_MODE;
}

#endif
