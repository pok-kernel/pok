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
#ifdef POK_APEX_ERROR_MODULE_SHUTDOWN_PROBE
#include <core/shutdown.h>
#endif
#include <libc.h>

#if defined(POK_APEX_ERROR_HM_RESTART_PROBE) ||                                \
    defined(POK_APEX_ERROR_BACKLOG_RESTART_PROBE)
static void request_hm_restart(uint8_t partition, bool_t warm) {
#ifdef POK_CONFIG_SMALL_APEX_HANDLER_MASK
  if (!pok_small_hm_request_restart(partition, warm))
    printf("[apex-error-fallback] HM restart request rejected\n");
#else
  pok_partitions[partition].mode =
      warm ? POK_PARTITION_MODE_INIT_WARM : POK_PARTITION_MODE_INIT_COLD;
  pok_partitions[partition].start_condition = HM_PARTITION_RESTART;
  pok_partition_reinit(partition);
  /* Some ports apply the selected context at trap exit. */
  pok_global_sched();
#endif
}
#endif

void pok_partition_error(uint8_t partition, uint32_t error) {
#ifdef POK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE
  if (partition == 0 && error == POK_ERROR_KIND_PARTITION_HANDLER &&
      pok_partitions[partition].thread_error == POK_SCHED_CURRENT_THREAD) {
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
#ifdef POK_APEX_ERROR_BACKLOG_COLD_RESTART_PROBE
    const bool_t warm = FALSE;
#else
    const bool_t warm = TRUE;
#endif
    printf("[apex-error-fallback] Partition HM %s-restarted the full FIFO\n",
           warm ? "warm" : "cold");
    request_hm_restart(partition, warm);
#else
    printf("[apex-error-fallback] Partition HM received FIFO overflow\n");
#endif
    return;
  }
#endif
  if (partition == 0 && error == POK_ERROR_KIND_ILLEGAL_REQUEST &&
      pok_partitions[partition].thread_error == POK_SCHED_CURRENT_THREAD) {
    printf("[apex-error-fallback] Partition HM received unread error "
           "ILLEGAL_REQUEST\n");
    return;
  }
  (void)error;
  printf("[apex-error-fallback] Unexpected health-monitor event\n");
}

void pok_partition_application_error(uint8_t partition, const char *message,
                                     uint32_t length) {
  if (partition != 0) {
    printf("[apex-error-fallback] Unexpected health-monitor partition\n");
    return;
  }
  const uint32_t handler = pok_partitions[partition].thread_error;
  const bool_t normal =
      pok_partitions[partition].mode == POK_PARTITION_MODE_NORMAL;
  const bool_t valid = handler ? length == 3 && message && message[0] == 'H' &&
                                     message[1] == 0 && message[2] == '!'
                       : normal ? length == 0 && !message
                                : length == 1 && message && message[0] == 'I';
  if (!valid) {
    printf("[apex-error-fallback] Unexpected health-monitor payload\n");
    return;
  }
#ifdef POK_APEX_ERROR_HM_RESTART_PROBE
  if (!handler && normal) {
#ifdef POK_APEX_ERROR_HM_COLD_RESTART_PROBE
    const bool_t warm = FALSE;
#else
    const bool_t warm = TRUE;
#endif
    printf("[apex-error-fallback] Partition HM requested %s restart\n",
           warm ? "warm" : "cold");
    request_hm_restart(partition, warm);
    return;
  }
#endif
#ifdef POK_APEX_ERROR_BACKLOG_PROBE
  if (handler == POK_SCHED_CURRENT_THREAD && handler != 0) {
    pok_error_declare(POK_ERROR_KIND_NUMERIC_ERROR);
    pok_error_declare(POK_ERROR_KIND_ILLEGAL_REQUEST);
#ifdef POK_APEX_ERROR_BACKLOG_OVERFLOW_PROBE
    pok_error_declare(POK_ERROR_KIND_STACK_OVERFLOW);
    pok_error_declare(POK_ERROR_KIND_MEMORY_VIOLATION);
    pok_error_declare(POK_ERROR_KIND_HARDWARE_FAULT);
#ifdef POK_APEX_ERROR_BACKLOG_RESTART_PROBE
    return; /* Some ports complete the switch at trap exit. */
#endif
#endif
  }
#endif
  if (!handler)
    printf("[apex-error-fallback] Partition HM received error without process "
           "handler\n");
  else if (handler == POK_SCHED_CURRENT_THREAD)
    printf("[apex-error-fallback] Partition HM received error raised by "
           "handler\n");
  else
    printf("[apex-error-fallback] Unexpected application-error caller\n");
}

#if defined(POK_APEX_ERROR_MODULE_PROBE) ||                                    \
    defined(POK_APEX_ERROR_MODULE_HANDLER_PROBE)
#ifdef POK_APEX_ERROR_MODULE_HANDLER_PROBE
bool_t pok_application_error_targets_module(uint8_t partition) {
  return partition == 0 && pok_partitions[partition].thread_error != 0 &&
         pok_partitions[partition].thread_error == POK_SCHED_CURRENT_THREAD;
}
#elif defined(POK_APEX_ERROR_MODULE_SHUTDOWN_PROBE)
bool_t pok_application_error_targets_module(uint8_t partition) {
  return partition == 0;
}
#elif !defined(POK_CONFIG_APPLICATION_ERROR_MODULE_ROUTES)
#error "The module fallback fixture must use a generated route table"
#endif

void pok_module_application_error(uint8_t partition, const char *message,
                                  uint32_t length) {
#ifdef POK_APEX_ERROR_MODULE_HANDLER_PROBE
  const char tag = 'H';
#else
  const char tag = 'M';
#endif
  if (partition != 0 || length != 3 || !message || message[0] != tag ||
      message[1] != 0 || message[2] != '!') {
    printf("[apex-error-fallback] Unexpected module HM payload\n");
    return;
  }
  printf("[apex-error-fallback] Module HM received original application error "
         "payload\n");
#ifdef POK_APEX_ERROR_MODULE_SHUTDOWN_PROBE
  printf("[apex-error-fallback] Module HM taking shutdown action\n");
  pok_shutdown();
  printf("[apex-error-fallback] Unexpected return from module shutdown\n");
#endif
}
#endif
