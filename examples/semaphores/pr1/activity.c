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
#include <arinc653/semaphore.h>
#include <core/shutdown.h>

static volatile bool_t native_phase_done;

char *pok_arinc653_semaphores_names[POK_CONFIG_ARINC653_NB_SEMAPHORES] = {
    "semaphore"};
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
#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
    if (native_phase_done) {
      RETURN_CODE_TYPE rc;
      pok_thread_sleep(20000);
      SIGNAL_SEMAPHORE(0, &rc);
      if (rc != NO_ERROR) {
        printf("P1T1: APEX semaphore signal failed\n");
        pok_shutdown();
      }
      pok_thread_stop_self();
    }
#endif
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
#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
  SEMAPHORE_NAME_TYPE name = "semaphore";
  SEMAPHORE_NAME_TYPE prefix = "sem";
  SEMAPHORE_ID_TYPE id = -1;
  RETURN_CODE_TYPE rc;
  GET_SEMAPHORE_ID(name, &id, &rc);
  if (rc != NO_ERROR || id != 0)
    pok_shutdown();
  CREATE_SEMAPHORE(name, 1, 1, FIFO, &id, &rc);
  if (rc != NO_ACTION || id != 0)
    pok_shutdown();
  SIGNAL_SEMAPHORE(id, &rc);
  if (rc != NO_ACTION) {
    printf("P1T2: full APEX semaphore signal must return NO_ACTION\n");
    pok_shutdown();
  }
  id = -1;
  GET_SEMAPHORE_ID(prefix, &id, &rc);
  if (rc != INVALID_CONFIG || id != -1)
    pok_shutdown();
#endif
  while (1) {
    printf("P1T2: I will wait for the semaphores\n");
    ret = pok_sem_wait(sid, 0);
    printf("P1T2: pok_sem_wait, ret=%d\n", ret);
    ret = pok_sem_wait(sid, 0);
    printf("P1T2: pok_sem_wait, ret=%d\n", ret);
#ifdef POK_SEMAPHORES_EXAMPLE_SMOKE_TEST
    /* The native phase ends at the second token delivery. */
    native_phase_done = TRUE;
    WAIT_SEMAPHORE(0, 0, &rc);
    if (rc != NO_ERROR) {
      printf("P1T2: APEX semaphore token expected\n");
      pok_shutdown();
    }
    WAIT_SEMAPHORE(0, 1, &rc);
    if (rc != TIMED_OUT)
      printf("P1T2: APEX semaphore timeout expected\n");
    WAIT_SEMAPHORE(0, 0, &rc);
    if (rc != NOT_AVAILABLE)
      printf("P1T2: empty semaphore poll should not wait\n");
    WAIT_SEMAPHORE(0, 100000000, &rc);
    if (rc == NO_ERROR)
      printf("P1T2: APEX semaphore waiter woke before timeout\n");
    pok_shutdown();
#endif
    pok_thread_sleep(2000000);
  }
}
