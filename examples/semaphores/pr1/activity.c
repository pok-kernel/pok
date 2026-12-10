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

#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <core/semaphore.h>
#include <core/thread.h>
#include <libc/stdio.h>
#include <types.h>

extern uint8_t sid;
uint8_t val;

void *pinger_job() {
  pok_ret_t ret;
  while (1) {
    printf("P1T1: I will signal semaphores\n");
    ret = pok_sem_signal(sid);
    printf("P1T1: pok_sem_signal, ret=%d\n", ret);
#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
    /* Keep both signals in the first slot. */
    pok_thread_sleep(1000);
#else
    pok_thread_sleep(2000000);
#endif
  }
}

void *pinger_job2() {
  pok_ret_t ret;
  while (1) {
    printf("P1T2: I will wait for the semaphores\n");
    ret = pok_sem_wait(sid, 0);
    printf("P1T2: pok_sem_wait, ret=%d\n", ret);
    ret = pok_sem_wait(sid, 0);
    printf("P1T2: pok_sem_wait, ret=%d\n", ret);
#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
    pok_shutdown();
#endif
    pok_thread_sleep(2000000);
  }
}
