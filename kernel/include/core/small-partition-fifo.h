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

#ifndef POK_CORE_SMALL_PARTITION_FIFO_H
#define POK_CORE_SMALL_PARTITION_FIFO_H

#ifdef POK_CONFIG_ARM_FIFO_DEPTH
#include "../../../libpok/include/arinc653/arm-fifo.h"

#include <core/apex-blocking.h>
#include <core/apex-period-time.h>
#include <middleware/framed-ring.h>

static uint8_t fifo[POK_CONFIG_ARM_FIFO_DEPTH *
                    POK_FRAME_SLOT_SIZE(POK_CONFIG_ARM_FIFO_SIZE)];
static pok_framed_ring_t fifo_ring;
static bool_t fifo_open[2];
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
static bool_t fifo_priority[2];
/* Retain one checked transfer per blocked worker. */
static struct {
  bool_t pending, granted, saved_receive;
  uint32_t op, address, length;
  uint64_t deadline, order;
} fifo_wait[POK_CONFIG_NB_THREADS];
static uint64_t fifo_next_wait_order;
/* Only one receive can hold a grant at a time. If CLEAR discards the ring
 * before that receiver runs, retain its already assigned frame separately. */
static uint8_t fifo_cleared_receive[POK_CONFIG_ARM_FIFO_SIZE];
static pok_port_size_t fifo_cleared_length;

static void fifo_preserve_granted_receive(uint32_t owner) {
  const pok_partition_t *part = &pok_partitions[owner];
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    if (fifo_wait[t].pending && fifo_wait[t].granted &&
        !fifo_wait[t].saved_receive) {
      fifo_wait[t].saved_receive =
          pok_framed_peek(&fifo_ring, fifo, POK_CONFIG_ARM_FIFO_SIZE,
                          fifo_cleared_receive, sizeof(fifo_cleared_receive),
                          &fifo_cleared_length) == POK_ERRNO_OK;
      return;
    }
}

static void fifo_restart(uint8_t pid) {
  /* Keep the port association and channel contents, just as on the
   * generic backend. Only the old processes' pending operations expire. */
  if (pid != POK_CONFIG_ARM_FIFO_SOURCE &&
      pid != POK_CONFIG_ARM_FIFO_DESTINATION)
    return;
  const pok_partition_t *part = &pok_partitions[pid];
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    fifo_wait[t].pending = fifo_wait[t].granted = FALSE;
}

static bool_t fifo_pending_peer(uint8_t owner, uint32_t arity, uint32_t tid,
                                uint32_t operation) {
  const pok_partition_t *part = &pok_partitions[owner];
  return arity == 2 && operation == 1 && tid >= part->thread_index_low &&
         tid - part->thread_index_low < part->thread_index &&
         tid != POK_SCHED_CURRENT_THREAD && tid != part->thread_main &&
         tid != part->thread_error && fifo_wait[tid].pending;
}

static void fifo_wake(uint32_t owner);
static bool_t fifo_reserved(uint32_t owner) {
  const pok_partition_t *part = &pok_partitions[owner];
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    if (fifo_wait[t].pending && fifo_wait[t].granted)
      return TRUE;
  return FALSE;
}
static void fifo_cancel(uint32_t tid) {
  const bool_t granted = fifo_wait[tid].granted;
  fifo_wait[tid].pending = fifo_wait[tid].granted = FALSE;
  if (granted)
    fifo_wake(pok_threads[tid].partition);
}

static pok_ret_t fifo_suspend_resume(uint32_t tid, bool_t resume) {
  pok_thread_t *thread = &pok_threads[tid];
  if (thread->period != 0 && thread->period != INFINITE_TIME_VALUE)
    return POK_ERRNO_MODE;
  if (!resume) {
    if (thread->state == POK_STATE_SUSPENDED_EVENT)
      return POK_ERRNO_READY;
    if (thread->state != POK_STATE_WAITING && thread->state != POK_STATE_LOCK)
      return POK_ERRNO_MODE;
    thread->state = POK_STATE_SUSPENDED_EVENT;
    return POK_ERRNO_OK;
  }
  if (thread->state != POK_STATE_SUSPENDED_EVENT)
    return POK_ERRNO_READY;
  if (fifo_wait[tid].granted || POK_GETTICK() >= fifo_wait[tid].deadline)
    pok_sched_unlock_thread(tid);
  else {
    thread->state = fifo_wait[tid].deadline == ~(uint64_t)0 ? POK_STATE_LOCK
                                                            : POK_STATE_WAITING;
    fifo_wake(thread->partition);
  }
  return POK_ERRNO_OK;
}

static unsigned fifo_wait_count(uint32_t owner) {
  const pok_partition_t *part = &pok_partitions[owner];
  unsigned count = 0;
  const uint64_t now = POK_GETTICK();
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    count += fifo_wait[t].pending && !fifo_wait[t].granted &&
             now < fifo_wait[t].deadline;
  return count;
}

static void fifo_wake(uint32_t owner) {
  const pok_partition_t *part = &pok_partitions[owner];
  if (fifo_reserved(owner) ||
      (owner == POK_CONFIG_ARM_FIFO_SOURCE ? fifo_ring.full
                                           : pok_framed_empty(&fifo_ring)))
    return;
  const bool_t priority =
      fifo_priority[owner == POK_CONFIG_ARM_FIFO_DESTINATION];
  const uint64_t now = POK_GETTICK();
  uint32_t first = part->thread_index_high;
  uint64_t oldest = 0;
  for (uint32_t t = part->thread_index_low; t < part->thread_index_high; ++t)
    if (fifo_wait[t].pending && now < fifo_wait[t].deadline &&
        (pok_threads[t].state == POK_STATE_LOCK ||
         pok_threads[t].state == POK_STATE_WAITING ||
         pok_threads[t].state == POK_STATE_SUSPENDED_EVENT)) {
      /* Compare ticket ages, so a counter rollover preserves arrival order. */
      const uint64_t age = fifo_next_wait_order - fifo_wait[t].order;
      if (first == part->thread_index_high ||
          pok_apex_framed_waiter_precedes(priority, pok_threads[t].priority,
                                          age, pok_threads[first].priority,
                                          oldest)) {
        first = t;
        oldest = age;
      }
    }
  if (first != part->thread_index_high) {
    fifo_wait[first].granted = TRUE;
    if (pok_threads[first].state != POK_STATE_SUSPENDED_EVENT)
      pok_sched_unlock_thread(first);
  }
}

#else
static unsigned fifo_wait_count(uint32_t owner) {
  (void)owner;
  return 0;
}

static void fifo_wake(uint32_t owner) { (void)owner; }
#endif

static uint32_t fifo_transfer(uint32_t op, uint32_t address, uint32_t length) {
  if (op == FIFO_SEND) {
    const pok_ret_t ret = pok_framed_push(&fifo_ring, fifo, sizeof(fifo),
                                          POK_CONFIG_ARM_FIFO_SIZE,
                                          (const void *)address, length);
    if (ret != POK_ERRNO_OK)
      return ret == POK_ERRNO_FULL ? FIFO_NOT_AVAILABLE : FIFO_INVALID_PARAM;
    fifo_wake(POK_CONFIG_ARM_FIFO_DESTINATION);
  } else {
    pok_port_size_t actual;
    const pok_ret_t ret =
        pok_framed_peek(&fifo_ring, fifo, POK_CONFIG_ARM_FIFO_SIZE,
                        (void *)address, POK_CONFIG_ARM_FIFO_SIZE, &actual);
    if (ret != POK_ERRNO_OK)
      return ret == POK_ERRNO_EMPTY ? FIFO_NOT_AVAILABLE : FIFO_INVALID_PARAM;
    *(uint32_t *)length = actual;
    pok_framed_pop(&fifo_ring, sizeof(fifo), POK_CONFIG_ARM_FIFO_SIZE);
    fifo_wake(POK_CONFIG_ARM_FIFO_SOURCE);
  }
  return FIFO_OK;
}

#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
static uint32_t fifo_complete(uint32_t tid) {
  const bool_t granted = fifo_wait[tid].granted;
  fifo_wait[tid].pending = fifo_wait[tid].granted = FALSE;
  if (!granted)
    return FIFO_TIMED_OUT;
  uint32_t rc;
  if (fifo_wait[tid].saved_receive) {
    memcpy((void *)fifo_wait[tid].address, fifo_cleared_receive,
           fifo_cleared_length);
    *(uint32_t *)fifo_wait[tid].length = fifo_cleared_length;
    rc = FIFO_OK;
  } else {
    rc = fifo_transfer(fifo_wait[tid].op, fifo_wait[tid].address,
                       fifo_wait[tid].length);
  }
  fifo_wake(pok_threads[tid].partition);
  return rc;
}
#endif

static bool_t fifo_writable(uint32_t base, uint32_t addr, uint32_t size) {
  return contains(base + REGION_SIZE, REGION_SIZE, addr, size);
}

#if defined(POK_ARM_LAB) && defined(POK_CONFIG_ARM_LAB_UART_OWNER)
/* These endpoints use the UART ring and the bounded framebuffer sink,
 * rather than allocating another queue between the APEX call and the driver. */
static bool_t lab_port_name(uint32_t base, uint32_t address, const char *name) {
  for (unsigned i = 0;; ++i) {
    if (!contains(base, SLOT_SIZE, address, i + 1) ||
        ((const char *)address)[i] != name[i])
      return FALSE;
    if (!name[i])
      return TRUE;
  }
}

static uint32_t lab_fifo(uint32_t base, uint32_t owner, uint32_t op,
                         const struct arm_fifo_request *req) {
  static bool_t open[2];
  const bool_t lookup = op == FIFO_CREATE || op == FIFO_ID;
  unsigned index;
  if (owner == POK_CONFIG_ARM_LAB_UART_OWNER &&
      (lookup ? lab_port_name(base, req->address, POK_CONFIG_ARM_LAB_UART_NAME)
              : req->id == 3))
    index = 0;
  else if (owner == POK_CONFIG_ARM_LAB_PIXELS_OWNER &&
           (lookup ? lab_port_name(base, req->address,
                                   POK_CONFIG_ARM_LAB_PIXELS_NAME)
                   : req->id == 4))
    index = 1;
  else
    return (~0u);
  const unsigned length = LAB_BATCH_UPDATES * (index ? 4 : 2);
  if (lookup) {
    if ((req->id & 3) || !fifo_writable(base, req->id, 4))
      return FIFO_INVALID_PARAM;
    if (op == FIFO_CREATE && (req->length != length || req->depth != 1 ||
                              req->direction != !index || req->discipline))
      return FIFO_INVALID_CONFIG;
    if (op == FIFO_ID && !open[index])
      return FIFO_INVALID_CONFIG;
    *(uint32_t *)req->id = index + 3;
    if (open[index] && op == FIFO_CREATE)
      return FIFO_NO_ACTION;
    open[index] = TRUE;
    return FIFO_OK;
  }
  if (!open[index])
    return FIFO_INVALID_MODE;
  if (op == FIFO_RECV && !index) {
    if ((req->length & 3) || !fifo_writable(base, req->length, 4) ||
        !fifo_writable(base, req->address, length) ||
        (req->length < req->address + length && req->address < req->length + 4))
      return FIFO_INVALID_PARAM;
    uint16_t events[LAB_BATCH_UPDATES];
    pok_lab_receive(events);
    unsigned count = 0;
    while (count < LAB_BATCH_UPDATES && events[count] != LAB_RX_EMPTY)
      ++count;
    if (!count)
      return FIFO_NOT_AVAILABLE;
    memcpy((void *)req->address, events, count * sizeof(*events));
    *(uint32_t *)req->length = count * sizeof(*events);
    return FIFO_OK;
  }
  if (op == FIFO_SEND && index) {
    if ((req->address & 3) || (req->length & 3) || !req->length ||
        req->length > length ||
        !contains(base, SLOT_SIZE, req->address, req->length))
      return FIFO_INVALID_PARAM;
    const uint32_t *updates = (const uint32_t *)req->address;
    const unsigned count = req->length / sizeof(*updates);
    for (unsigned i = 0; i < count; ++i) {
      const uint32_t update = updates[i];
      if (update && (!(update >> 8) || (update >> 8) > LAB_IMAGE_BYTES ||
                     (update & 0xffu) == 0xffu ||
                     ((update >> 8) == LAB_IMAGE_BYTES && i + 1 != count)))
        return FIFO_INVALID_PARAM;
    }
    if (pok_lab_frame_pending())
      return FIFO_NOT_AVAILABLE;
    for (unsigned i = 0; i < count; ++i)
      pok_lab_display(updates[i]);
    return FIFO_OK;
  }
  return FIFO_INVALID_MODE;
}
#endif

static uint32_t fifo_call(uint32_t base, uint32_t owner, uint32_t op,
                          uint32_t addr) {
  struct arm_fifo_request req;
  const bool_t source = owner == POK_CONFIG_ARM_FIFO_SOURCE;
  const unsigned end = source ? 0 : 1;
  const char *name = source ? POK_CONFIG_ARM_FIFO_SOURCE_NAME
                            : POK_CONFIG_ARM_FIFO_DESTINATION_NAME;
  if (!contains(base, SLOT_SIZE, addr, sizeof(req)))
    return FIFO_INVALID_PARAM;
  memcpy(&req, (void *)addr, sizeof(req));
  if (op == FIFO_CREATE &&
      pok_partitions[owner].mode == POK_PARTITION_MODE_NORMAL)
    return FIFO_INVALID_MODE;
#ifndef POK_CONFIG_ARM_FIFO_BLOCKING
  if ((op == FIFO_SEND || op == FIFO_RECV) && (req.depth || req.direction))
    return FIFO_INVALID_PARAM;
#endif
#if defined(POK_ARM_LAB) && defined(POK_CONFIG_ARM_LAB_UART_OWNER)
  const uint32_t device = lab_fifo(base, owner, op, &req);
  if (device != (~0u))
    return device;
#endif
  if (owner != POK_CONFIG_ARM_FIFO_SOURCE &&
      owner != POK_CONFIG_ARM_FIFO_DESTINATION)
    return op == FIFO_CREATE || op == FIFO_ID ? FIFO_INVALID_CONFIG
                                              : FIFO_INVALID_PARAM;
  if (op == FIFO_CREATE || op == FIFO_ID) {
    for (unsigned i = 0;; ++i) {
      if (!contains(base, SLOT_SIZE, req.address, i + 1))
        return FIFO_INVALID_PARAM;
      if (((const char *)req.address)[i] != name[i])
        return FIFO_INVALID_CONFIG;
      if (!name[i])
        break;
    }
    if ((req.id & 3) || !fifo_writable(base, req.id, 4))
      return FIFO_INVALID_PARAM;
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    const uint32_t max_discipline = 1;
#else
    const uint32_t max_discipline = 0;
#endif
    if (op == FIFO_CREATE &&
        (req.length != POK_CONFIG_ARM_FIFO_SIZE ||
         req.depth != POK_CONFIG_ARM_FIFO_DEPTH || req.direction != end ||
         req.discipline > max_discipline))
      return FIFO_INVALID_CONFIG;
    if (op == FIFO_ID && !fifo_open[end])
      return FIFO_INVALID_CONFIG;
    *(uint32_t *)req.id = end + 1;
    if (op == FIFO_CREATE && fifo_open[end])
      return FIFO_NO_ACTION;
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    if (op == FIFO_CREATE)
      fifo_priority[end] = req.discipline == 1;
#endif
    fifo_open[end] = TRUE;
    return FIFO_OK;
  }
  if (req.id != end + 1)
    return FIFO_INVALID_PARAM;
  if (!fifo_open[end])
    return FIFO_INVALID_PARAM;
  switch (op) {
  case FIFO_SEND:
  case FIFO_RECV: {
    if (source != (op == FIFO_SEND))
      return FIFO_INVALID_MODE;
    if (source) {
      if (!req.length)
        return FIFO_INVALID_PARAM;
      if (req.length > POK_CONFIG_ARM_FIFO_SIZE)
        return FIFO_INVALID_CONFIG;
      if (!contains(base, SLOT_SIZE, req.address, req.length))
        return FIFO_INVALID_PARAM;
    } else if ((req.length & 3) || !fifo_writable(base, req.length, 4) ||
               !fifo_writable(base, req.address, POK_CONFIG_ARM_FIFO_SIZE) ||
               (req.length >= req.address &&
                req.length - req.address < POK_CONFIG_ARM_FIFO_SIZE)) {
      return FIFO_INVALID_PARAM;
    }
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    const uint64_t timeout = ((uint64_t)req.direction << 32) | req.depth;
    uint64_t deadline;
    if (!pok_apex_framed_deadline(POK_GETTICK(), timeout, &deadline))
      return FIFO_INVALID_PARAM;
    const uint32_t result = fifo_reserved(owner)
                                ? FIFO_NOT_AVAILABLE
                                : fifo_transfer(op, req.address, req.length);
    if (result != FIFO_NOT_AVAILABLE)
      return result;
    const pok_ret_t admission = pok_apex_framed_wait_check(
        timeout, deadline, timeout ? POK_GETTICK() : 0);
    if (admission != POK_ERRNO_OK) {
      if (!source && admission != POK_ERRNO_UNAVAILABLE)
        *(uint32_t *)req.length = 0;
      return admission == POK_ERRNO_UNAVAILABLE ? FIFO_NOT_AVAILABLE
             : admission == POK_ERRNO_MODE      ? FIFO_INVALID_MODE
                                                : FIFO_TIMED_OUT;
    }
    const uint32_t t = POK_SCHED_CURRENT_THREAD;
    fifo_wait[t].pending = TRUE;
    fifo_wait[t].granted = fifo_wait[t].saved_receive = FALSE;
    fifo_wait[t].op = op;
    fifo_wait[t].address = req.address;
    fifo_wait[t].length = req.length;
    fifo_wait[t].deadline = deadline;
    fifo_wait[t].order = fifo_next_wait_order++;
    if (timeout == ~(uint64_t)0)
      POK_CURRENT_THREAD.state = POK_STATE_LOCK;
    else
      pok_sched_lock_current_thread_timed(deadline);
    return FIFO_TIMED_OUT;
#else
    return fifo_transfer(op, req.address, req.length);
#endif
  }
  case FIFO_STATUS: {
    struct arm_fifo_status status = {
        pok_framed_count(&fifo_ring, sizeof(fifo), POK_CONFIG_ARM_FIFO_SIZE),
        POK_CONFIG_ARM_FIFO_DEPTH, POK_CONFIG_ARM_FIFO_SIZE, end,
        fifo_wait_count(owner)};
    if (!fifo_writable(base, req.address, sizeof(status)))
      return FIFO_INVALID_PARAM;
    memcpy((void *)req.address, &status, sizeof(status));
    return FIFO_OK;
  }
  case FIFO_CLEAR:
    if (source)
      return FIFO_INVALID_MODE;
#ifdef POK_CONFIG_ARM_FIFO_BLOCKING
    fifo_preserve_granted_receive(owner);
#endif
    fifo_ring = (pok_framed_ring_t){0};
    fifo_wake(POK_CONFIG_ARM_FIFO_SOURCE);
    return FIFO_OK;
  default:
    return FIFO_INVALID_PARAM;
  }
}
#endif

#endif
