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

#include <core/shutdown.h>
#include <core/syscall.h>
#include <core/time.h>
#include <libc/stdio.h>

#ifdef POK_SMALL_THREE_SLOT_TEST
#include <arinc653/event.h>

char *pok_arinc653_events_names[] = {"restart-event"};

static bool_t check_restart_event(void) {
  EVENT_NAME_TYPE name = "restart-event";
  EVENT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  CREATE_EVENT(name, &id, &rc);
  if (rc != NO_ERROR)
    return FALSE;
  WAIT_EVENT(id, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return FALSE;
  SET_EVENT(id, &rc);
  return rc == NO_ERROR;
}
#endif

static volatile unsigned int initialized = 23;
static volatile unsigned int zeroed;

#ifndef POK_PEER_DATA
#define POK_PEER_DATA 0x2000c000u
#endif

int main(void) {
  /* B is not configured for thread sleep, even when A is. */
  if (pok_syscall2(POK_SYSCALL_THREAD_SLEEP, 1, 0) != POK_ERRNO_EPERM)
    return 1;

  pok_time_t now;
  if (pok_time_gettick(&now) != POK_ERRNO_OK || initialized != 23 ||
      zeroed != 0)
    return 1;

#ifdef POK_SMALL_THREE_SLOT_TEST
  if (!check_restart_event()) {
    printf("Unexpected event state across cold restart\n");
    return 1;
  }
#endif

  if (now >= 10000000 && now < 20000000) {
    printf("[rp2350] B\n");
    initialized = 99;
    zeroed = 42;
    /* Read A's data region. Only the memory protection hardware can prevent
     * this direct load. */
    (void)*(volatile uint32_t *)POK_PEER_DATA;
    printf("[rp2350] isolation guard failed\n");
    for (;;)
      asm volatile("nop");
  } else if (now >= 30000000 && now < 40000000) {
    printf("[rp2350] B restarted cold; PASS\n");
    pok_shutdown();
  }
  return 1;
}
