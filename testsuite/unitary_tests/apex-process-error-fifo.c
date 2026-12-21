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

#include <core/process-error-fifo.h>

static bool_t push(pok_process_error_fifo_t *fifo, uint32_t id) {
  pok_error_status_t report = {
      .error_kind = id % 2 ? POK_ERROR_KIND_NUMERIC_ERROR
                           : POK_ERROR_KIND_APPLICATION_ERROR,
      .failed_thread = id,
      .failed_addr = id + 16,
      .msg = {'A', 0, 'Z'},
      .msg_size = id % 2 ? 0 : 3,
  };
  return pok_process_error_fifo_push(fifo, &report);
}

static bool_t check_front(const pok_process_error_fifo_t *fifo, uint32_t id) {
  const pok_error_status_t *report = pok_process_error_fifo_front(fifo);
  if (!report || report->failed_thread != id || report->failed_addr != id + 16)
    return FALSE;
  if (id % 2)
    return report->error_kind == POK_ERROR_KIND_NUMERIC_ERROR &&
           report->msg_size == 0;
  return report->error_kind == POK_ERROR_KIND_APPLICATION_ERROR &&
         report->msg_size == 3 && report->msg[0] == 'A' &&
         report->msg[1] == 0 && report->msg[2] == 'Z';
}

int main(void) {
  pok_process_error_fifo_t fifo;
  pok_process_error_fifo_reset(&fifo);
  if (pok_process_error_fifo_front(&fifo) || pok_process_error_fifo_pop(&fifo))
    return 1;

  for (uint32_t i = 0; i < POK_PROCESS_ERROR_FIFO_CAPACITY; ++i)
    if (!push(&fifo, i))
      return 2;
  if (push(&fifo, 99) || !check_front(&fifo, 0) || !check_front(&fifo, 0))
    return 3;
  if (!pok_process_error_fifo_pop(&fifo) ||
      !push(&fifo, POK_PROCESS_ERROR_FIFO_CAPACITY))
    return 4;
  for (uint32_t i = 1; i <= POK_PROCESS_ERROR_FIFO_CAPACITY; ++i)
    if (!check_front(&fifo, i) || !pok_process_error_fifo_pop(&fifo))
      return 5;
  if (pok_process_error_fifo_front(&fifo) || pok_process_error_fifo_pop(&fifo))
    return 6;

  if (!push(&fifo, 9))
    return 7;
  pok_process_error_fifo_reset(&fifo);
  if (pok_process_error_fifo_front(&fifo) || !push(&fifo, 10) ||
      !check_front(&fifo, 10))
    return 8;
  return 0;
}
