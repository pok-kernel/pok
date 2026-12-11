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
#ifdef POK_MUTEX_EXAMPLE_SMOKE_TEST
#include <core/shutdown.h>

static volatile bool_t holding;
static volatile bool_t attempting;
static volatile bool_t releasing;
static unsigned int value;

static void require(bool_t condition, const char *operation) {
  if (!condition) {
    printf("[mutex] failed: %s\n", operation);
    pok_shutdown();
  }
}

void *pinger_job() {
  require(pok_mutex_lock(mid) == POK_ERRNO_OK, "owner lock");
  printf("[mutex] owner acquired lock\n");
  holding = TRUE;

  /* The contender announces its attempt before entering the blocking call.
   * Keep the lock across another sleep so it can reach that call. */
  while (!attempting)
    require(pok_thread_sleep(1000) == POK_ERRNO_OK, "owner wait");
  require(pok_thread_sleep(10000) == POK_ERRNO_OK, "hold lock");

  value = 42;
  printf("[mutex] owner releasing lock\n");
  releasing = TRUE;
  require(pok_mutex_unlock(mid) == POK_ERRNO_OK, "owner unlock");
  pok_thread_wait_infinite();
  return NULL;
}

void *pinger_job2() {
  while (!holding)
    require(pok_thread_sleep(1000) == POK_ERRNO_OK, "contender wait");

  printf("[mutex] contender attempting lock\n");
  attempting = TRUE;
  require(pok_mutex_lock(mid) == POK_ERRNO_OK, "contender lock");
  require(releasing && value == 42, "handoff and protected value");
  printf("[mutex] contender acquired value %u\n", value);
  require(pok_mutex_unlock(mid) == POK_ERRNO_OK, "contender unlock");
  printf("[mutex] contender released lock\n");
  pok_shutdown();
  return NULL;
}
#else
uint8_t val;

void *pinger_job() {
  pok_ret_t ret;
  while (1) {
    ret = pok_mutex_lock(mid);
    printf("mutex lock, ret=%d\n", ret);
    val = 10;
    printf("Hello, I'm task one in partition one, before sleep val=%d\n", val);
    pok_thread_sleep(100000);
    printf("Hello, I'm task one in partition one, after sleep val=%d\n", val);
    ret = pok_mutex_unlock(mid);
    printf("mutex unlock, ret=%d\n", ret);
    pok_thread_sleep(1000000);
  }
}

void *pinger_job2() {
  pok_ret_t ret;
  while (1) {
    ret = pok_mutex_lock(mid);
    printf("mutex lock, ret=%d\n", ret);
    printf("Hello, I'm task two in partition one, value before change=%d\n",
           val);
    val = 5;
    pok_thread_sleep(200000);
    printf("Hello, I'm task two in partition one, value after change=%d\n",
           val);
    ret = pok_mutex_unlock(mid);
    printf("mutex unlock, ret=%d\n", ret);
    pok_thread_sleep(500000);
  }
}
#endif
