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

#include <arch/x86/ioports.h>
#include <arch/x86/pci.h>
#include <bsp.h>
#include <libc.h>
#include <types.h>

#include <core/apex-blocking.h>
#include <core/apex-period-time.h>
#include <core/debug.h>
#include <core/error.h>
#include <core/lockobj.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/syscall.h>
#include <core/thread.h>
#include <core/time.h>
#include <errno.h>

#include <middleware/port.h>
#include <middleware/sampling.h>

#ifdef POK_NEEDS_PORTS_SAMPLING
#include "../../libpok/include/arinc653/sampling-request.h"
#endif

#if defined POK_NEEDS_PORTS_QUEUEING || defined POK_NEEDS_PORTS_SAMPLING ||    \
    defined POK_NEEDS_PORTS_VIRTUAL
extern uint32_t pok_ports_names_max_len;
#endif

#if defined(POK_NEEDS_PORTS_SAMPLING) || defined(POK_NEEDS_PORTS_QUEUEING)
extern pok_port_t pok_ports[POK_CONFIG_NB_PORTS];

static bool_t apex_port_is_created(pok_port_id_t id) {
  return id < POK_CONFIG_NB_PORTS && pok_ports[id].ready;
}
#endif

// Bellow, POK_NEEDS_PCI is kept for backward compatibility with code generators
#if (defined POK_NEEDS_RTL8029 || defined POK_NEEDS_PCI)
#include <drivers/rtl8029.h>
#endif

// Check that the syscall has been given the right number of arguments
#define CHECK_NARGS(expected_nargs)                                            \
  do {                                                                         \
    if (args->nargs != (expected_nargs)) {                                     \
      return POK_ERRNO_EINVAL;                                                 \
    }                                                                          \
  } while (0)

// Check that the given pointer and size belong to the calling partition
#define CHECK_PTR(ptr, sz)                                                     \
  do {                                                                         \
    if (!pok_check_ptr_in_partition(infos->partition, (ptr), (sz))) {          \
      return POK_ERRNO_EINVAL;                                                 \
    }                                                                          \
  } while (0)

#ifdef POK_NEEDS_PORTS_SAMPLING
/* Translate guest offsets and local middleware port IDs at the trap boundary.
 */
static enum apex_sampling_result
apex_sampling_call(const pok_syscall_info_t *infos, uint32_t op,
                   uint32_t offset) {
#define SAMPLE_CHECK_PTR(ptr, size)                                            \
  do {                                                                         \
    if (!pok_check_ptr_in_partition(infos->partition, (void *)(ptr), (size)))  \
      return APEX_SAMPLE_INVALID_PARAM;                                        \
  } while (0)
  struct apex_sampling_request req;
  const uint32_t base = infos->base_addr;
  SAMPLE_CHECK_PTR(offset, sizeof(req));
  memcpy(&req, (void *)(base + offset), sizeof(req));

  if (op == SAMPLING_CREATE || op == SAMPLING_ID) {
    if (op == SAMPLING_CREATE &&
        pok_partitions[infos->partition].mode == POK_PARTITION_MODE_NORMAL)
      return APEX_SAMPLE_INVALID_MODE;
    SAMPLE_CHECK_PTR(req.address, pok_ports_names_max_len + 1);
    SAMPLE_CHECK_PTR(req.id, sizeof(uint32_t));
    char *name = (void *)(base + req.address);
    pok_port_id_t id;
    if (pok_port_sampling_id(name, &id) != POK_ERRNO_OK ||
        id >= POK_CONFIG_NB_PORTS || !pok_own_port(infos->partition, id))
      return APEX_SAMPLE_INVALID_CONFIG;

    if (op == SAMPLING_ID) {
      if (!apex_port_is_created(id))
        return APEX_SAMPLE_INVALID_CONFIG;
      const uint32_t result = id;
      memcpy((void *)(base + req.id), &result, sizeof(result));
      return APEX_SAMPLE_OK;
    }

    if (!pok_apex_sample_config_valid(req.length, POK_PORT_MAX_SIZE,
                                      req.refresh) ||
        (req.direction != APEX_SAMPLE_SOURCE &&
         req.direction != APEX_SAMPLE_DESTINATION))
      return APEX_SAMPLE_INVALID_CONFIG;
    const pok_port_direction_t direction = req.direction == APEX_SAMPLE_SOURCE
                                               ? POK_PORT_DIRECTION_OUT
                                               : POK_PORT_DIRECTION_IN;
#ifdef POK_CONFIG_APEX_SAMPLING_PORTS
    static const struct {
      pok_port_size_t size;
      pok_port_direction_t direction;
    } configured[POK_CONFIG_NB_PORTS] = POK_CONFIG_APEX_SAMPLING_PORTS;
    if (req.length != configured[id].size ||
        direction != configured[id].direction)
      return APEX_SAMPLE_INVALID_CONFIG;
#endif
    const pok_ret_t rc =
        pok_port_sampling_create(name, req.length, direction, req.refresh, &id);
    if (rc != POK_ERRNO_OK && rc != POK_ERRNO_EXISTS)
      return APEX_SAMPLE_INVALID_CONFIG;
    const uint32_t result = id;
    memcpy((void *)(base + req.id), &result, sizeof(result));
    return rc == POK_ERRNO_EXISTS ? APEX_SAMPLE_NO_ACTION : APEX_SAMPLE_OK;
  }

  if (req.id >= POK_CONFIG_NB_PORTS || !pok_own_port(infos->partition, req.id))
    return APEX_SAMPLE_INVALID_PARAM;
  const pok_port_t *port = &pok_ports[req.id];
  if (!port->ready || port->kind != POK_PORT_KIND_SAMPLING)
    return APEX_SAMPLE_INVALID_PARAM;

  switch (op) {
  case SAMPLING_WRITE: {
    const pok_ret_t rc = pok_apex_sample_write_check(
        port->direction == POK_PORT_DIRECTION_OUT, port->size, req.length);
    if (rc != POK_ERRNO_OK)
      return rc == POK_ERRNO_DIRECTION ? APEX_SAMPLE_INVALID_MODE
             : rc == POK_ERRNO_SIZE    ? APEX_SAMPLE_INVALID_CONFIG
                                       : APEX_SAMPLE_INVALID_PARAM;
    SAMPLE_CHECK_PTR(req.address, req.length);
    return pok_port_sampling_write(req.id, (void *)(base + req.address),
                                   req.length) == POK_ERRNO_OK
               ? APEX_SAMPLE_OK
               : APEX_SAMPLE_INVALID_PARAM;
  }
  case SAMPLING_READ: {
    if (port->direction != POK_PORT_DIRECTION_IN)
      return APEX_SAMPLE_INVALID_MODE;
    if (!apex_sampling_read_layout_valid(&req, port->size))
      return APEX_SAMPLE_INVALID_PARAM;
    SAMPLE_CHECK_PTR(req.length, sizeof(uint32_t));
    SAMPLE_CHECK_PTR(req.validity, sizeof(uint32_t));
    pok_port_size_t length;
    bool_t valid;
    const pok_ret_t rc = pok_port_sampling_read(
        req.id, (void *)(base + req.address), &length, &valid);
    if (rc != POK_ERRNO_OK && rc != POK_ERRNO_EMPTY)
      return APEX_SAMPLE_INVALID_PARAM;
    const uint32_t validity = valid;
    memcpy((void *)(base + req.length), &length, sizeof(length));
    memcpy((void *)(base + req.validity), &validity, sizeof(validity));
    return rc == POK_ERRNO_EMPTY ? APEX_SAMPLE_NO_ACTION : APEX_SAMPLE_OK;
  }
  case SAMPLING_STATUS: {
    if (port->partition != infos->partition)
      return APEX_SAMPLE_INVALID_PARAM;
    SAMPLE_CHECK_PTR(req.address, sizeof(struct apex_sampling_status));
    const struct apex_sampling_status out = {
        .refresh = port->refresh,
        .size = port->size,
        .direction = port->direction == POK_PORT_DIRECTION_OUT
                         ? APEX_SAMPLE_SOURCE
                         : APEX_SAMPLE_DESTINATION,
        .valid = port->last_sample_read_valid,
    };
    memcpy((void *)(base + req.address), &out, sizeof(out));
    return APEX_SAMPLE_OK;
  }
  default:
    return APEX_SAMPLE_INVALID_PARAM;
  }
#undef SAMPLE_CHECK_PTR
}
#endif

/**
 * \file kernel/core/syscalls.c
 * \brief This file implement generic system calls
 * \author Julien Delange
 */

pok_ret_t pok_core_syscall(const pok_syscall_id_t syscall_id,
                           const pok_syscall_args_t *args,
                           const pok_syscall_info_t *infos) {
  switch (syscall_id) {
#if defined(POK_NEEDS_CONSOLE) || defined(POK_NEEDS_DEBUG)
  case POK_SYSCALL_CONSWRITE:
    CHECK_PTR((void *)args->arg1, args->arg2);

    if (pok_cons_write((const char *)args->arg1 + infos->base_addr,
                       args->arg2)) {
      return POK_ERRNO_OK;
    } else {
      return POK_ERRNO_EINVAL;
    }
#endif
#ifdef POK_NEEDS_CONSOLE
  case POK_SYSCALL_GETCHAR:
    CHECK_PTR((void *)args->arg1, NULL);

    pok_cons_get_char((char *)args->arg1 + infos->base_addr);
    return POK_ERRNO_OK;
#endif

#ifdef POK_NEEDS_PORTS_VIRTUAL
  case POK_SYSCALL_MIDDLEWARE_VIRTUAL_CREATE:
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);

    CHECK_PTR((void *)args->arg2, sizeof(pok_port_id_t));

    return pok_port_virtual_id(
        (char *)(args->arg1 + infos->base_addr),
        (pok_port_id_t *)(args->arg2 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_VIRTUAL_NB_DESTINATIONS:
    CHECK_PTR((void *)args->arg2, sizeof(uint32_t));

    return pok_port_virtual_nb_destinations(
        (pok_port_id_t)(args->arg1),
        (uint32_t *)(args->arg2 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_VIRTUAL_DESTINATION:
    CHECK_PTR((void *)args->arg3, sizeof(uint32_t));

    return pok_port_virtual_destination(
        (pok_port_id_t)(args->arg1), (uint32_t)(args->arg2),
        (uint32_t *)(args->arg3 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_VIRTUAL_GET_GLOBAL:
    CHECK_PTR((void *)args->arg2, sizeof(pok_port_id_t));

    return pok_port_virtual_get_global(
        (pok_port_id_t)(args->arg1),
        (pok_port_id_t *)(args->arg2 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_VIRTUAL_NODE:
    CHECK_PTR((void *)args->arg2, sizeof(uint32_t));

    return pok_port_virtual_node((uint32_t)(args->arg1),
                                 (uint8_t *)(args->arg2 + infos->base_addr));
#endif

#ifdef POK_NEEDS_MAC_ADDR
  case POK_SYSCALL_MIDDLEWARE_NODE_MAC_ADDR:
    CHECK_PTR((void *)args->arg1, 6);

    CHECK_PTR((void *)args->arg2, sizeof(uint32_t));

    return pok_node_mac_addr((uint8_t *)(args->arg1 + infos->base_addr),
                             (char *)(args->arg2 + infos->base_addr));
#endif

#if defined POK_NEEDS_GETTICK
  case POK_SYSCALL_GETTICK:
    CHECK_PTR((void *)args->arg1, sizeof(uint64_t));

    uint64_t *const addr = (uint64_t *)(args->arg1 + infos->base_addr);
    *addr = POK_GETTICK();
    return POK_ERRNO_OK;
#endif

  case POK_SYSCALL_APEX_THREAD_CREATE: {
    CHECK_PTR((void *)args->arg1, sizeof(uint32_t));
    pok_thread_attr_t attr;
    CHECK_PTR((void *)args->arg2, sizeof(attr));
    memcpy(&attr, (const void *)(args->arg2 + infos->base_addr), sizeof(attr));
    if (attr.stack_size == 0 || attr.stack_size > POK_USER_STACK_SIZE)
      return POK_ERRNO_PARAM;
    if (!pok_partition_apex_period_valid((uint8_t)infos->partition,
                                         attr.period))
      return POK_ERRNO_SIZE;
    return pok_partition_thread_create(
        (uint32_t *)(args->arg1 + infos->base_addr), &attr,
        (uint8_t)infos->partition);
  }

  case POK_SYSCALL_THREAD_CREATE:
    CHECK_PTR((void *)args->arg1, sizeof(uint32_t));

    CHECK_PTR((void *)args->arg2, sizeof(pok_thread_attr_t));

    return pok_partition_thread_create(
        (uint32_t *)(args->arg1 + infos->base_addr),
        (pok_thread_attr_t *)(args->arg2 + infos->base_addr),
        (uint8_t)infos->partition);

#ifdef POK_NEEDS_THREAD_SLEEP
  case POK_SYSCALL_THREAD_SLEEP:
    if (args->arg2 > 2)
      return POK_ERRNO_EINVAL;
    if (args->arg2) {
      uint64_t delay = (uint64_t)args->arg1 * 1000;
      if (args->arg2 == 2) {
        CHECK_PTR((void *)args->arg1, sizeof(delay));
        memcpy(&delay, (const void *)(args->arg1 + infos->base_addr),
               sizeof(delay));
      }
      if (!pok_apex_can_block())
        return POK_ERRNO_MODE;
      if (!delay) {
        pok_sched_yield_apex();
        return POK_ERRNO_OK;
      }
      uint64_t deadline;
      if (!pok_apex_time_add(POK_GETTICK(), delay, &deadline))
        return POK_ERRNO_EINVAL;
      return pok_thread_sleep_at(deadline);
    }
    return pok_thread_sleep(args->arg1);
#endif

#ifdef POK_NEEDS_THREAD_SLEEP_UNTIL
  case POK_SYSCALL_THREAD_SLEEP_UNTIL:
    return pok_thread_sleep_until(args->arg1);
#endif

  case POK_SYSCALL_THREAD_PERIOD:
    /* The APEX caller requests the periodic-process mode check. */
    if (args->arg1 != 0 &&
        (!pok_apex_can_block() || POK_CURRENT_THREAD.period == 0 ||
         POK_CURRENT_THREAD.period == INFINITE_TIME_VALUE))
      return POK_ERRNO_MODE;
    return args->arg1 ? pok_sched_end_period_apex() : pok_sched_end_period();

  case POK_SYSCALL_THREAD_SUSPEND:
    return pok_thread_suspend();

#ifdef POK_NEEDS_THREAD_ID
  case POK_SYSCALL_THREAD_ID:
    CHECK_PTR((void *)args->arg1, sizeof(uint32_t));

    return pok_sched_get_current((uint32_t *)(args->arg1 + infos->base_addr));
#endif
  case POK_SYSCALL_THREAD_STATUS:
    CHECK_PTR((void *)args->arg2, sizeof(pok_thread_attr_t));

    return pok_thread_get_status(
        args->arg1, (pok_thread_attr_t *)(args->arg2 + infos->base_addr));

  case POK_SYSCALL_THREAD_DELAYED_START:
    return pok_thread_delayed_start(args->arg1, args->arg2);
#if defined(__i386__) || defined(__powerpc__) || defined(__sparc__)
  case POK_SYSCALL_APEX_DELAYED_START: {
    uint64_t delay;
    CHECK_PTR((void *)args->arg2, sizeof(delay));
    memcpy(&delay, (const void *)(args->arg2 + infos->base_addr),
           sizeof(delay));
    return pok_thread_delayed_start_apex(args->arg1, delay);
  }
#endif
  case POK_SYSCALL_THREAD_SET_PRIORITY:
    return pok_thread_set_priority(args->arg1, args->arg2);
  case POK_SYSCALL_APEX_SET_PRIORITY:
    return pok_thread_set_priority_apex(args->arg1, args->arg2);
  case POK_SYSCALL_THREAD_RESUME:
    if (args->arg2 != 0)
      return pok_thread_resume_apex(args->arg1);
    return pok_thread_resume(args->arg1);
  case POK_SYSCALL_THREAD_SUSPEND_TARGET:
    if (args->arg2 != 0)
      return pok_thread_suspend_apex(args->arg1);
    return pok_thread_suspend_target(args->arg1);
  case POK_SYSCALL_THREAD_RESTART:
    return pok_partition_restart_thread(args->arg1);
  case POK_SYSCALL_THREAD_STOP:
    if (args->arg2 != 0)
      return pok_thread_stop_apex(args->arg1);
    return pok_partition_stop_thread(args->arg1);

  /**
   * STOPSELF used by the error thread
   */
  case POK_SYSCALL_THREAD_STOPSELF:
    if (args->arg2 == 1)
      pok_sched_stop_self_apex();
    else
      pok_sched_stop_self();
    return POK_ERRNO_OK;

  case POK_SYSCALL_PARTITION_SET_MODE:
    return pok_partition_set_mode_current((pok_partition_mode_t)args->arg1);

  case POK_SYSCALL_PARTITION_GET_ID:
    CHECK_PTR((void *)args->arg1, sizeof(uint8_t));

    return pok_current_partition_get_id(
        (uint8_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_PERIOD:
    CHECK_PTR((void *)args->arg1, sizeof(uint64_t));

    return pok_current_partition_get_period(
        (uint64_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_DURATION:
    CHECK_PTR((void *)args->arg1, sizeof(uint64_t));

    return pok_current_partition_get_duration(
        (uint64_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_LOCK_LEVEL:
    CHECK_PTR((void *)args->arg1, sizeof(uint32_t));

    return pok_current_partition_get_lock_level(
        (uint32_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_OPERATING_MODE:
    CHECK_PTR((void *)args->arg1, sizeof(pok_partition_mode_t));

    return pok_current_partition_get_operating_mode(
        (pok_partition_mode_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_ASSIGNED_CORES:
    CHECK_PTR((void *)args->arg1, sizeof(uint32_t));
    return pok_current_partition_get_assigned_cores(
        (uint32_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_PARTITION_GET_START_CONDITION:
    CHECK_PTR((void *)args->arg1, sizeof(pok_start_condition_t));

    return pok_current_partition_get_start_condition(
        (pok_start_condition_t *)(args->arg1 + infos->base_addr));

  case POK_SYSCALL_ERROR_HANDLER_CREATE:
    if (!POK_CURRENT_PARTITION.thread_error &&
        (args->arg1 == 0 || args->arg1 > POK_USER_STACK_SIZE))
      return POK_ERRNO_SIZE;
    return pok_error_thread_create(args->arg1, (void *)(args->arg2));

  case POK_SYSCALL_ERROR_RAISE_APPLICATION_ERROR:
    CHECK_PTR((void *)args->arg1, args->arg2);

    pok_error_raise_application_error((char *)(args->arg1 + infos->base_addr),
                                      args->arg2);
    return POK_ERRNO_OK;

  case POK_SYSCALL_ERROR_GET:
    if (args->arg2 > 2)
      return POK_ERRNO_EINVAL;
    CHECK_PTR((void *)args->arg1, sizeof(pok_error_status_t));

    return pok_error_get((pok_error_status_t *)(args->arg1 + infos->base_addr),
                         args->arg2);

    /* Middleware syscalls */
#ifdef POK_NEEDS_PORTS_SAMPLING
  case POK_SYSCALL_MIDDLEWARE_SAMPLING_CREATE:
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);

    CHECK_PTR((void *)args->arg5, sizeof(pok_port_id_t));

    return pok_port_sampling_create(
        (char *)(args->arg1 + infos->base_addr), (pok_port_size_t)args->arg2,
        (pok_port_direction_t)args->arg3, (uint64_t)args->arg4,
        (pok_port_id_t *)(args->arg5 + infos->base_addr));

  case POK_SYSCALL_APEX_SAMPLING:
    /* PReP and LEON3 report all five register slots. */
    if (args->nargs < 2)
      return (pok_ret_t)APEX_SAMPLE_INVALID_PARAM;
    return (pok_ret_t)apex_sampling_call(infos, args->arg1, args->arg2);

  case POK_SYSCALL_MIDDLEWARE_SAMPLING_WRITE:
    CHECK_PTR((void *)args->arg2, args->arg3);

    return pok_port_sampling_write(
        (const pok_port_id_t)args->arg1,
        (const void *)((void *)args->arg2 + infos->base_addr),
        (const uint8_t)args->arg3);

  case POK_SYSCALL_MIDDLEWARE_SAMPLING_READ:
    /* arg2 is checked later in pok_port_sampling_read() once we know access
     * size */

    CHECK_PTR((void *)args->arg3, sizeof(pok_port_size_t));

    CHECK_PTR((void *)args->arg4, sizeof(bool_t));

    return pok_port_sampling_read(
        (const pok_port_id_t)args->arg1, (void *)args->arg2 + infos->base_addr,
        (pok_port_size_t *)(args->arg3 + infos->base_addr),
        (bool_t *)(args->arg4 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_SAMPLING_ID:
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);

    CHECK_PTR((void *)args->arg2, sizeof(pok_port_id_t));

    return pok_port_sampling_id(
        (char *)(args->arg1 + infos->base_addr),
        (pok_port_id_t *)(args->arg2 + infos->base_addr));

#ifndef POK_GENERATED_CODE
  case POK_SYSCALL_MIDDLEWARE_SAMPLING_STATUS:
    CHECK_PTR((void *)args->arg2, sizeof(pok_port_sampling_status_t));

    return pok_port_sampling_status(
        (const pok_port_id_t)args->arg1,
        (pok_port_sampling_status_t *)(args->arg2 + infos->base_addr));
#endif /* POK_GENERATED_CODE */
#endif /* POK_NEEDS_PORTS_SAMPLING */

#ifdef POK_NEEDS_PORTS_QUEUEING
  case POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE:
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);

    CHECK_PTR((void *)args->arg5, sizeof(pok_port_id_t));

    return pok_port_queueing_create(
        (char *)(args->arg1 + infos->base_addr), (pok_port_size_t)args->arg2,
        (pok_port_direction_t)args->arg3,
        (pok_port_queueing_discipline_t)args->arg4,
        (pok_port_id_t *)(args->arg5 + infos->base_addr));

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE_FRAMED: {
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);
    CHECK_PTR((void *)args->arg2, sizeof(pok_queueing_framed_config_t));
    CHECK_PTR((void *)args->arg3, sizeof(pok_port_id_t));

    pok_queueing_framed_config_t config;
    memcpy(&config, (void *)(args->arg2 + infos->base_addr), sizeof(config));
    if ((config.direction != POK_PORT_DIRECTION_IN &&
         config.direction != POK_PORT_DIRECTION_OUT) ||
        (config.discipline != POK_QUEUEING_DISCIPLINE_FIFO &&
         config.discipline != POK_QUEUEING_DISCIPLINE_PRIORITY))
      return POK_ERRNO_EINVAL;
    return pok_port_queueing_create_framed(
        (char *)(args->arg1 + infos->base_addr), config.max_message_size,
        config.max_messages, config.direction, config.discipline,
        (pok_port_id_t *)(args->arg3 + infos->base_addr));
  }

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_CLEAR_FRAMED:
    if (args->arg1 >= POK_CONFIG_NB_PORTS)
      return POK_ERRNO_EINVAL;
    return pok_port_queueing_framed_clear(args->arg1);

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS_FRAMED: {
    if (args->arg1 >= POK_CONFIG_NB_PORTS)
      return POK_ERRNO_EINVAL;
    CHECK_PTR((void *)args->arg2, sizeof(pok_queueing_framed_status_t));

    pok_queueing_framed_status_t status;
    const pok_ret_t ret = pok_port_queueing_framed_status(args->arg1, &status);
    if (ret == POK_ERRNO_OK)
      memcpy((void *)(args->arg2 + infos->base_addr), &status, sizeof(status));
    return ret;
  }

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED:
  case POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE_FRAMED: {
    if (args->arg1 >= POK_CONFIG_NB_PORTS)
      return POK_ERRNO_EINVAL;
    const pok_port_id_t port = args->arg1;
    const pok_port_size_t capacity = pok_port_queueing_framed_capacity(port);
    if (!capacity)
      return POK_ERRNO_PORT;

    const uint64_t timeout = ((uint64_t)args->arg5 << 32) | args->arg4;
    if (syscall_id == POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED) {
      if (!args->arg3)
        return POK_ERRNO_EINVAL;
      if (args->arg3 > capacity)
        return POK_ERRNO_SIZE;
      CHECK_PTR((void *)args->arg2, args->arg3);
      return pok_port_queueing_send(
          port, (void *)(args->arg2 + infos->base_addr), args->arg3, timeout);
    }

    CHECK_PTR((void *)args->arg2, capacity);
    CHECK_PTR((void *)args->arg3, sizeof(pok_port_size_t));
    pok_port_size_t length;
    const pok_ret_t ret = pok_port_queueing_receive(
        port, timeout, capacity, (void *)(args->arg2 + infos->base_addr),
        &length);
    if (ret == POK_ERRNO_OK || ret == POK_ERRNO_MODE)
      memcpy((void *)(args->arg3 + infos->base_addr), &length, sizeof(length));
    return ret;
  }

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND:
    CHECK_PTR((void *)args->arg2, args->arg3);

    return pok_port_queueing_send(
        (const pok_port_id_t)args->arg1,
        (const void *)((void *)args->arg2 + infos->base_addr),
        (const uint8_t)(args->arg3), (const uint64_t)args->arg4);

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE:
    CHECK_PTR((void *)args->arg4, args->arg3);

    CHECK_PTR((void *)args->arg5, sizeof(pok_port_size_t));

    return pok_port_queueing_receive(
        (const pok_port_id_t)args->arg1, (uint64_t)args->arg2,
        (pok_port_size_t)args->arg3,
        (void *)((void *)args->arg4 + infos->base_addr),
        (pok_port_size_t *)(args->arg5 + infos->base_addr));

  case POK_SYSCALL_APEX_QUEUEING_ID: {
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);
    CHECK_PTR((void *)args->arg2, sizeof(pok_port_id_t));

    pok_port_id_t id;
    const pok_ret_t ret =
        pok_port_queueing_id((char *)(args->arg1 + infos->base_addr), &id);
    if (ret != POK_ERRNO_OK)
      return ret;
    if (!apex_port_is_created(id))
      return POK_ERRNO_NOTFOUND;
    *(pok_port_id_t *)(args->arg2 + infos->base_addr) = id;
    return POK_ERRNO_OK;
  }

  case POK_SYSCALL_MIDDLEWARE_QUEUEING_ID:
    CHECK_PTR((void *)args->arg1, pok_ports_names_max_len + 1);

    CHECK_PTR((void *)args->arg2, sizeof(pok_port_id_t));

    return pok_port_queueing_id(
        (char *)(args->arg1 + infos->base_addr),
        (pok_port_id_t *)(args->arg2 + infos->base_addr));

#ifndef POK_GENERATED_CODE
  case POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS:
    CHECK_PTR((void *)args->arg2, sizeof(pok_port_queueing_status_t));

    return pok_port_queueing_status(
        (const pok_port_id_t)args->arg1,
        (pok_port_queueing_status_t *)(args->arg2 + infos->base_addr));
#endif
#endif /* POK_NEEDS_PORTS_QUEUEING */

#ifdef POK_NEEDS_LOCKOBJECTS
  case POK_SYSCALL_LOCKOBJ_CREATE:
    CHECK_PTR((void *)args->arg1, sizeof(pok_lockobj_id_t));

    CHECK_PTR((void *)args->arg2, sizeof(pok_lockobj_attr_t));

    return pok_lockobj_partition_create(
        (pok_lockobj_id_t *)(args->arg1 + infos->base_addr),
        (pok_lockobj_attr_t *)(args->arg2 + infos->base_addr));

  case POK_SYSCALL_LOCKOBJ_OPERATION:
    if (args->arg2 == NULL) {
      return pok_lockobj_partition_wrapper((const uint8_t)args->arg1, NULL);
    } else {
      CHECK_PTR((void *)args->arg2, sizeof(pok_lockobj_lockattr_t));
      pok_lockobj_lockattr_t *attr =
          (pok_lockobj_lockattr_t *)(args->arg2 + infos->base_addr);
      if (attr->operation == LOCKOBJ_OPERATION_SEM_BEGIN_BUFFER_COPY) {
        pok_lockobj_lockattr_t local;
        memcpy(&local, attr, sizeof(local));
        if (!local.timeout || local.timeout > 0xffffffffu ||
            local.timeout % _Alignof(pok_buffer_ring_state_t))
          return POK_ERRNO_EINVAL;
        CHECK_PTR((void *)(uint32_t)local.timeout,
                  sizeof(pok_buffer_ring_state_t));
        local.timeout += infos->base_addr;
        if (local.timeout > 0xffffffffu)
          return POK_ERRNO_EINVAL;
        return pok_lockobj_partition_wrapper((const uint8_t)args->arg1, &local);
      }
      return pok_lockobj_partition_wrapper((const uint8_t)args->arg1, attr);
    }
#endif /* POK_NEEDS_LOCKOBJECTS */

#ifdef POK_NEEDS_IO
  case POK_SYSCALL_INB:
    if ((args->arg1 < pok_partitions[infos->partition].io_min) ||
        (args->arg1 > pok_partitions[infos->partition].io_max)) {
      return -POK_ERRNO_EPERM;
    } else {
      return inb((unsigned short)args->arg1);
    }

  case POK_SYSCALL_OUTB:
    if ((args->arg1 < pok_partitions[infos->partition].io_min) ||
        (args->arg1 > pok_partitions[infos->partition].io_max)) {
      return -POK_ERRNO_EPERM;
    } else {
      outb((unsigned short)args->arg1, (unsigned char)args->arg2);
      return POK_ERRNO_OK;
    }
#endif /* POK_NEEDS_IO */

#ifdef POK_NEEDS_PCI
  case POK_SYSCALL_PCI_REGISTER:
    CHECK_PTR((void *)args->arg1, sizeof(s_pci_device));

    return pci_register((void *)args->arg1 + infos->base_addr,
                        infos->partition);
#endif /* POK_NEEDS_PCI */

// Bellow, POK_NEEDS_PCI is kept for backward compatibility with code generators
#if (defined POK_NEEDS_RTL8029 || defined POK_NEEDS_PCI)
  case POK_SYSCALL_RTL8929_READ:
    CHECK_PTR((void *)args->arg2, args->arg3);

    return rtl8029_read((pok_port_id_t)(args->arg1),
                        (uint32_t *)(args->arg2 + infos->base_addr),
                        (uint32_t)(args->arg3));

  case POK_SYSCALL_RTL8929_POLL_AND_READ:
    CHECK_PTR((void *)args->arg2, sizeof(uint32_t));

    rtl8029_poll_and_read((pok_port_id_t)(args->arg1),
                          (uint32_t *)(args->arg2 + infos->base_addr),
                          (uint32_t)(args->arg3));

    break;

  case POK_SYSCALL_RTL8929_WRITE:
    CHECK_PTR((void *)args->arg2, sizeof(uint32_t));

    rtl8029_write((pok_port_id_t)(args->arg1),
                  (uint32_t *)(args->arg2 + infos->base_addr),
                  (uint32_t)(args->arg3));
    break;

  case POK_SYSCALL_RTL8929_POLL:
    rtl8029_poll();
    break;

  case POK_SYSCALL_RTL8929_CLEAR:
    rtl8029_clear();
    break;

  case POK_SYSCALL_RTL8929_INIT:
    rtl8029_init();
    break;
#endif

#ifdef POK_NEEDS_SHUTDOWN

  case POK_SYSCALL_SHUTDOWN:
    CHECK_NARGS(0);
    pok_shutdown();

    // If the execution reaches this point that means the shutdown has failed
    // or is asynchronous and takes time.
    pok_arch_preempt_disable();
    while (1)
      ;

#endif

  /**
   * Here is the default syscall handler. In this case, the syscall
   * ID was not properly identified and thus, we should return an
   * error. If error management is activated, we raise an error
   * in kernel of partitions, calling the error handler.
   */
  default:
    pok_error_declare(POK_ERROR_KIND_ILLEGAL_REQUEST);
    pok_sched_activate_error_thread();
    break;
  }

  return POK_ERRNO_EINVAL;
}
