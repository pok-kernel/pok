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

#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <core/time.h>
#include <libc/stdio.h>

static uint32_t first_id, second_id, high_id;
static volatile unsigned trace;
static volatile int timer_armed;

static void check(int ok, int line) {
  if (!ok) {
    printf("FIFO failure: line %d, trace %u\n", line, trace);
    pok_shutdown();
  }
}

#define CHECK(condition) check((condition), __LINE__)
#define OK(call) CHECK((call) == POK_ERRNO_OK)

static void first(void) {
  trace = trace * 10 + 1;
  for (;;)
    OK(pok_thread_suspend());
}

static void second(void) {
  trace = trace * 10 + 2;
  for (;;)
    OK(pok_thread_suspend());
}

static void high(void) {
  trace = trace * 10 + 3;
  OK(pok_thread_suspend());
  timer_armed = 1;
  OK(pok_thread_sleep(2000));
  trace = trace * 10 + 4;
  if (PREEMPTIVE) {
    OK(pok_thread_period());
    trace = trace * 10 + 5;
  }
  for (;;)
    OK(pok_thread_suspend());
}

static pok_time_t now(void) {
  pok_time_t time;
  OK(pok_time_get(&time));
  return time;
}

static void controller(void) {
  // Reverse creation order, with duplicate ready notification for second.
  OK(pok_thread_resume(second_id));
  OK(pok_thread_resume(first_id));
  OK(pok_thread_resume(second_id));
  CHECK(trace == 0);

  OK(pok_thread_resume(high_id));
  CHECK(trace == (PREEMPTIVE ? 3 : 0));
  OK(pok_thread_sleep(5000));
  CHECK(trace == (PREEMPTIVE ? 321 : 213));

  trace = 0;
  OK(pok_thread_resume(high_id));
  CHECK(timer_armed == PREEMPTIVE);

  if (PREEMPTIVE) {
    // No voluntary reschedule: a timer release must preempt us.
    pok_time_t deadline = now() + 10000000;
    while (!trace && now() < deadline)
      ;
    CHECK(trace == 4);
    deadline = now() + 20000000;
    while (trace == 4 && now() < deadline)
      ;
    CHECK(trace == 45);
    printf(
        "Priority FIFO: equal-priority order and timed/periodic preemption\n");
    for (;;)
      OK(pok_thread_suspend());
  } else {
    // Yield once so high arms its timer, then run past both its release
    // and a partition-window boundary without giving up the CPU.
    OK(pok_thread_sleep(1000));
    CHECK(timer_armed && trace == 0);
    pok_time_t deadline = now() + 35000000;
    while (now() < deadline)
      CHECK(trace == 0);
    OK(pok_thread_sleep(5000));
    CHECK(trace == 4);
    printf("Nonpreemptive FIFO: ready order and slot reentry\n");
    pok_shutdown();
  }
}

static uint32_t create(void (*entry)(void), uint8_t priority) {
  uint32_t id;
  pok_thread_attr_t attr = {0};
  OK(pok_thread_attr_init(&attr));
  attr.entry = entry;
  attr.priority = priority;
  if (PREEMPTIVE && entry == high) {
    attr.period = 20000000;
    attr.time_capacity = 10000000;
  }
  OK(pok_thread_create(&id, &attr));
  return id;
}

int main(void) {
  create(controller, 10);
  first_id = create(first, 10);
  second_id = create(second, 10);
  high_id = create(high, 20);
  OK(pok_thread_suspend_target(first_id));
  OK(pok_thread_suspend_target(second_id));
  OK(pok_thread_suspend_target(high_id));
  OK(pok_partition_set_mode(POK_PARTITION_MODE_NORMAL));
  return 0;
}
