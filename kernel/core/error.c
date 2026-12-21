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

#include <core/debug.h>
#include <core/error.h>
#include <core/partition.h>
#include <core/thread.h>
#include <types.h>

#include <libc.h>

pok_ret_t pok_error_thread_create(uint32_t stack_size, void *entry) {
  if (POK_CURRENT_PARTITION.thread_error != 0)
    return POK_ERRNO_EXISTS;
  if (POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_INIT_COLD &&
      POK_CURRENT_PARTITION.mode != POK_PARTITION_MODE_INIT_WARM)
    return POK_ERRNO_MODE;

  uint32_t tid;
  /* Thread creation also reads the timing and CPU-affinity fields. */
  pok_thread_attr_t attr = {0};
  pok_ret_t ret;

  attr.stack_size = stack_size;
  attr.priority = POK_THREAD_MAX_PRIORITY;
  attr.entry = entry;
  attr.time_capacity = 10000;

  ret = pok_partition_thread_create(&tid, &attr, POK_SCHED_CURRENT_PARTITION);

  if (ret != POK_ERRNO_OK) {
    return ret;
  }

  pok_sched_stop_thread(tid);
  POK_CURRENT_PARTITION.thread_error = tid;

  return (ret);
}

void pok_error_reset(uint8_t partition) {
  pok_partition_t *part = &pok_partitions[partition];
  part->apex_error_status_called = FALSE;
#if POK_CONFIG_NB_PROCESSORS == 1
  pok_process_error_fifo_reset(&part->process_errors);
#else
  part->error_status.error_kind = POK_ERROR_KIND_INVALID;
#endif
}

const pok_error_status_t *pok_error_pending(uint8_t partition) {
  const pok_partition_t *part = &pok_partitions[partition];
#if POK_CONFIG_NB_PROCESSORS == 1
  return pok_process_error_fifo_front(&part->process_errors);
#else
  return part->error_status.error_kind == POK_ERROR_KIND_INVALID
             ? NULL
             : &part->error_status;
#endif
}

void pok_error_discard(uint8_t partition) {
  pok_partition_t *part = &pok_partitions[partition];
#if POK_CONFIG_NB_PROCESSORS == 1
  pok_process_error_fifo_pop(&part->process_errors);
#else
  part->error_status.error_kind = POK_ERROR_KIND_INVALID;
#endif
}

/* Publish complete records before making the error handler runnable. */
static bool_t record_process_error(uint8_t kind, const char *message,
                                   uint32_t length) {
  pok_partition_t *part = &POK_CURRENT_PARTITION;
  pok_error_status_t status = {
      .error_kind = kind,
      .failed_thread = POK_SCHED_CURRENT_THREAD - part->thread_index_low,
      .msg_size = length,
  };
  if (length != 0)
    memcpy(status.msg, message, length);
#if POK_CONFIG_NB_PROCESSORS == 1
  if (!pok_process_error_fifo_push(&part->process_errors, &status)) {
    pok_partition_error(POK_SCHED_CURRENT_PARTITION,
                        POK_ERROR_KIND_PARTITION_HANDLER);
    return FALSE;
  }
#else
  part->error_status = status;
#endif
  return TRUE;
}

/* Declare a kernel-detected process error, or report it at partition level
 * if no process handler was registered. */
void pok_error_declare(const uint8_t error) {
  if (POK_CURRENT_PARTITION.thread_error != 0)
    record_process_error(error, NULL, 0);
  else
    pok_partition_error(POK_SCHED_CURRENT_PARTITION, error);
}

void pok_error_ignore() { /* Do nothing at this time */ }

#ifndef POK_USE_GENERATED_KERNEL_ERROR_HANDLER
void pok_kernel_error(uint32_t error) {
#ifdef POK_NEEDS_DEBUG
  printf("[KERNEL] [WARNING] Error %d (%s) was raised by the kernel but no "
         "error recovery was set\n",
         error, pok_error_message(error));
#else
  (void)error;
#endif /* POK_NEEDS_DEBUG */
  return;
}
#endif

#ifndef POK_USE_GENERATED_PARTITION_ERROR_HANDLER
void pok_partition_error(uint8_t partition, uint32_t error) {
#ifdef POK_NEEDS_DEBUG
  const char *error_msg = pok_error_message(error);
  printf("[KERNEL] [WARNING] Error %d (%s) was raised by partition %d but no "
         "error recovery was set\n",
         error, error_msg, partition);
  pok_fatal(error_msg);
#else
  (void)partition;
  (void)error;
#endif /* POK_NEEDS_DEBUG */
  return;
}
#endif /* POK_USE_GENERATED_PARTITION_ERROR_HANDLER */

#ifndef POK_USE_GENERATED_KERNEL_ERROR_CALLBACK
void pok_error_kernel_callback() {
#ifdef POK_NEEDS_DEBUG
  printf("[KERNEL] [WARNING] Kernel calls callback function but nothing was "
         "defined by the user\n");
  printf("[KERNEL] [WARNING] You MUST define the pok_error_partition_callback "
         "function\n");
#endif /* POK_NEEDS_DEBUG */
  return;
}
#endif /* POK_USE_GENERATED_KERNEL_ERROR_CALLBACK */

#ifndef POK_USE_GENERATED_PARTITION_ERROR_CALLBACK
void pok_error_partition_callback(uint32_t partition) {
#ifdef POK_NEEDS_DEBUG
  printf("[KERNEL] [WARNING] Partition %d calls callback function but nothing "
         "was defined by the user\n",
         partition);
  printf("[KERNEL] [WARNING] You MUST define the pok_error_partition_callback "
         "function\n");
#else
  (void)partition;
#endif
  return;
}
#endif /* POK_USE_GENERATED_PARTITION_ERROR_CALLBACK */

__attribute__((weak)) void pok_partition_application_error(uint8_t partition,
                                                           const char *message,
                                                           uint32_t length) {
  (void)message;
  (void)length;
  pok_partition_error(partition, POK_ERROR_KIND_APPLICATION_ERROR);
}

__attribute__((weak)) bool_t
pok_application_error_targets_module(uint8_t partition) {
#ifdef POK_CONFIG_APPLICATION_ERROR_MODULE_ROUTES
  static const uint8_t routes[] = POK_CONFIG_APPLICATION_ERROR_MODULE_ROUTES;
  _Static_assert(sizeof(routes) == POK_CONFIG_NB_PARTITIONS,
                 "one application-error route per partition");
  return partition < POK_CONFIG_NB_PARTITIONS && routes[partition] != 0;
#else
  (void)partition;
  return FALSE;
#endif
}

__attribute__((weak)) void pok_module_application_error(uint8_t partition,
                                                        const char *message,
                                                        uint32_t length) {
  (void)partition;
  (void)message;
  (void)length;
  pok_kernel_error(POK_ERROR_KIND_APPLICATION_ERROR);
}

void pok_error_raise_application_error(char *msg, uint32_t msg_size) {
  if (msg_size > POK_ERROR_MAX_MSG_SIZE)
    msg_size = POK_ERROR_MAX_MSG_SIZE;

  if (POK_CURRENT_PARTITION.thread_error == 0 ||
      POK_SCHED_CURRENT_THREAD == POK_CURRENT_PARTITION.thread_error) {
    char message[POK_ERROR_MAX_MSG_SIZE];
    if (msg_size != 0)
      memcpy(message, msg, msg_size);
    const uint8_t pid = POK_SCHED_CURRENT_PARTITION;
    const char *payload = msg_size ? message : NULL;
    if (pok_application_error_targets_module(pid))
      pok_module_application_error(pid, payload, msg_size);
    else
      pok_partition_application_error(pid, payload, msg_size);
    return;
  }

  if (record_process_error(POK_ERROR_KIND_APPLICATION_ERROR, msg, msg_size))
    pok_sched_activate_error_thread();
}

pok_ret_t pok_error_get(pok_error_status_t *status, uint32_t request) {
  if (POK_CURRENT_PARTITION.thread_error == 0 ||
      POK_SCHED_CURRENT_THREAD != POK_CURRENT_PARTITION.thread_error)
    return POK_ERRNO_EPERM;

  if (request != 0)
    POK_CURRENT_PARTITION.apex_error_status_called = TRUE;

  const uint8_t partition = POK_SCHED_CURRENT_PARTITION;
  const pok_error_status_t *pending = pok_error_pending(partition);
  if (!pending)
    return POK_ERRNO_UNAVAILABLE;

  status->error_kind = pending->error_kind;
  status->failed_thread = pending->failed_thread;
  status->failed_addr = pending->failed_addr;
  status->msg_size = pending->msg_size;
  memcpy(status->msg, pending->msg, pending->msg_size);
  /* Request 2 consumes the error and returns the full native thread ID. */
  if (request == 2)
    status->failed_thread += POK_CURRENT_PARTITION.thread_index_low;
  if (request != 0)
    pok_error_discard(partition);
  return POK_ERRNO_OK;
}

const char *pok_error_message(uint8_t error) {
  switch (error) {
  case POK_ERROR_KIND_INVALID:
    return "invalid";
  case POK_ERROR_KIND_DEADLINE_MISSED:
    return "deadline missed";
  case POK_ERROR_KIND_APPLICATION_ERROR:
    return "application error";
  case POK_ERROR_KIND_NUMERIC_ERROR:
    return "numeric error";
  case POK_ERROR_KIND_ILLEGAL_REQUEST:
    return "illegal request";
  case POK_ERROR_KIND_STACK_OVERFLOW:
    return "stack overflow";
  case POK_ERROR_KIND_MEMORY_VIOLATION:
    return "memory violation";
  case POK_ERROR_KIND_HARDWARE_FAULT:
    return "hardware fault";
  case POK_ERROR_KIND_POWER_FAIL:
    return "power failure";
  case POK_ERROR_KIND_PARTITION_CONFIGURATION:
    return "partition configuration error";
  case POK_ERROR_KIND_PARTITION_INIT:
    return "partition initialization error";
  case POK_ERROR_KIND_PARTITION_SCHEDULING:
    return "partition scheduling error";
  case POK_ERROR_KIND_PARTITION_HANDLER:
    return "partition handler";
  case POK_ERROR_KIND_PARTITION_PROCESS:
    return "partition process";
  case POK_ERROR_KIND_KERNEL_INIT:
    return "kernel initialization error";
  case POK_ERROR_KIND_KERNEL_SCHEDULING:
    return "kernel scheduling error";
  case POK_ERROR_KIND_KERNEL_CONFIG:
    return "kernel configuration error";
  default:
    return "unknown error";
  }
}
