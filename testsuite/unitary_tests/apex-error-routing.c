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

pok_partition_t pok_partitions[POK_CONFIG_NB_PARTITIONS];
uint8_t pok_current_partition = 1;
uint32_t current_threads[POK_CONFIG_NB_PROCESSORS];

static uint8_t hm_partition;
static uint32_t hm_code;
static uint32_t hm_calls;
static uint32_t process_handler_calls;

uint8_t pok_get_proc_id(void) { return 0; }

void pok_partition_error(uint8_t partition, uint32_t error) {
  hm_partition = partition;
  hm_code = error;
  ++hm_calls;
}

void pok_sched_activate_error_thread(void) { ++process_handler_calls; }

/* Model several reports arriving before dispatch, using the real kernel
 * producers and consumer but a host stub for scheduler activation. */
static int check_independent_reporters(void) {
  pok_error_status_t status;
  char binary[] = {'A', 0, 'Z'};
  const uint32_t first = 5, second = 3, handler = 4;
  const uint32_t previous_activations = process_handler_calls;

  current_threads[0] = first;
  pok_error_raise_application_error(binary, sizeof(binary));
  current_threads[0] = second;
  binary[0] = 'B';
  pok_error_raise_application_error(binary, 1);
  current_threads[0] = first;
  pok_error_declare(POK_ERROR_KIND_NUMERIC_ERROR);
  binary[0] = 'C';

  /* Neither a non-handler read nor resetting another partition can
   * consume or rearrange these reports. */
  status.failed_thread = 99;
  if (pok_error_get(&status, 2) != POK_ERRNO_EPERM ||
      status.failed_thread != 99)
    return 7;
  pok_error_reset(0);
  current_threads[0] = handler;
  if (pok_error_get(&status, 2) != POK_ERRNO_OK ||
      status.error_kind != POK_ERROR_KIND_APPLICATION_ERROR ||
      status.failed_thread != first || status.msg_size != sizeof(binary) ||
      status.msg[0] != 'A' || status.msg[1] != 0 || status.msg[2] != 'Z')
    return 8;
  if (pok_error_get(&status, 2) != POK_ERRNO_OK ||
      status.error_kind != POK_ERROR_KIND_APPLICATION_ERROR ||
      status.failed_thread != second || status.msg_size != 1 ||
      status.msg[0] != 'B')
    return 9;
  if (pok_error_get(&status, 2) != POK_ERRNO_OK ||
      status.error_kind != POK_ERROR_KIND_NUMERIC_ERROR ||
      status.failed_thread != first || status.msg_size != 0)
    return 10;
  if (pok_error_get(&status, 2) != POK_ERRNO_UNAVAILABLE ||
      process_handler_calls != previous_activations + 2 || hm_calls != 2)
    return 11;
  return 0;
}

int main(void) {
  pok_partition_t *part = &pok_partitions[1];
  char message[] = {'A', 'B'};
  part->thread_index_low = 2;
  pok_error_reset(1);
  current_threads[0] = 3;

  pok_error_raise_application_error(message, sizeof(message));
  if (hm_calls != 1 || hm_partition != 1 ||
      hm_code != POK_ERROR_KIND_APPLICATION_ERROR || process_handler_calls ||
      pok_error_pending(1) != NULL)
    return 1;

  part->thread_error = 4;
  pok_error_raise_application_error(message, sizeof(message));
  const pok_error_status_t *pending = pok_error_pending(1);
  if (!pending || hm_calls != 1 || process_handler_calls != 1 ||
      pending->error_kind != POK_ERROR_KIND_APPLICATION_ERROR ||
      pending->failed_thread != 1 || pending->msg_size != 2 ||
      pending->msg[0] != 'A' || pending->msg[1] != 'B')
    return 2;

  current_threads[0] = 4;
  message[0] = 'C';
  pok_error_raise_application_error(message, sizeof(message));
  if (hm_calls != 2 || hm_partition != 1 ||
      hm_code != POK_ERROR_KIND_APPLICATION_ERROR ||
      process_handler_calls != 1 || pending->failed_thread != 1 ||
      pending->msg[0] != 'A')
    return 3;
  pok_error_status_t status;
  if (pok_error_get(&status, 0) != POK_ERRNO_OK ||
      part->apex_error_status_called || status.msg[0] != 'A')
    return 4;
  if (pok_error_get(&status, 2) != POK_ERRNO_OK ||
      !part->apex_error_status_called || status.failed_thread != 3 ||
      status.msg[0] != 'A')
    return 5;
  part->apex_error_status_called = FALSE;
  if (pok_error_get(&status, 2) != POK_ERRNO_UNAVAILABLE ||
      !part->apex_error_status_called || status.msg[0] != 'A')
    return 6;
  return check_independent_reporters();
}
