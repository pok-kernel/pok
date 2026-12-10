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

#include <core/mutex.h>
#include <core/thread.h>
#include <libc/stdio.h>
#include <types.h>

extern uint8_t mid;

#ifdef POK_TIMED_MUTEX_EXAMPLE_SMOKE_TEST
#include <core/shutdown.h>
#include <core/time.h>

static volatile bool_t holding;
static volatile bool_t timed_out;
static unsigned int value;

static void check_status(const char *operation, pok_ret_t actual,
                         pok_ret_t expected) {
  if (actual != expected) {
    printf("[mutex] %s returned %d (expected %d)\n", operation, actual,
           expected);
    pok_shutdown();
  }
}

void *pinger_job() {
  check_status("owner lock", pok_mutex_lock(mid), POK_ERRNO_OK);
  printf("[mutex] owner acquired lock\n");
  holding = TRUE;

  /* Do not release the mutex until the contender's timed wait expires. */
  while (!timed_out)
    check_status("owner sleep", pok_thread_sleep(1000), POK_ERRNO_OK);

  value = 42;
  printf("[mutex] owner releasing value %u\n", value);
  check_status("owner unlock", pok_mutex_unlock(mid), POK_ERRNO_OK);
  pok_thread_wait_infinite();
  return NULL;
}

void *pinger_job2() {
  pok_time_t before, after;
  while (!holding)
    check_status("contender sleep", pok_thread_sleep(1000), POK_ERRNO_OK);

  check_status("start clock", pok_time_get(&before), POK_ERRNO_OK);
  check_status("contended trylock", pok_mutex_trylock(mid, 5000),
               POK_ERRNO_TIMEOUT);
  check_status("stop clock", pok_time_get(&after), POK_ERRNO_OK);
  if (after - before < 5000000ULL || after - before > 20000000ULL) {
    printf("[mutex] unexpected timeout after %u ns\n",
           (unsigned int)(after - before));
    pok_shutdown();
  }
  printf("[mutex] contended trylock timed out in 5-20 ms\n");
  timed_out = TRUE;

  check_status("retry trylock", pok_mutex_trylock(mid, 100000), POK_ERRNO_OK);
  printf("[mutex] contender acquired value %u\n", value);
  check_status("contender unlock", pok_mutex_unlock(mid), POK_ERRNO_OK);
  printf("[mutex] contender released lock\n");
  pok_shutdown();
  return NULL;
}
#else
void *pinger_job() {
  pok_ret_t ret;
  while (1) {
    printf("P1T1: before lock\n");
    ret = pok_mutex_lock(mid);
    printf("P1T1: mutex lock, ret=%d\n", ret);
    printf("P1T1: before sleep\n");
    pok_thread_sleep(10000);
    printf("P1T1: after sleep\n");
    ret = pok_mutex_unlock(mid);
    printf("P1T1: mutex unlock, ret=%d\n", ret);
  }
}

void *pinger_job2() {
  pok_ret_t ret;
  while (1) {
    printf("P1T2: before trylock\n");
    ret = pok_mutex_trylock(mid, 1000000);
    printf("P1T2: mutex trylock, ret=%d\n", ret);
    if (ret == POK_ERRNO_TIMEOUT) {
      printf("P1T2: TIMEOUT\n");
    }
    printf("P1T2: before sleep\n");
    pok_thread_sleep(2000);
    printf("P1T2: after sleep\n");
    if (ret != POK_ERRNO_TIMEOUT) {
      ret = pok_mutex_unlock(mid);
      printf("P1T2: mutex unlock, ret=%d\n", ret);
    }
  }
}
#endif
