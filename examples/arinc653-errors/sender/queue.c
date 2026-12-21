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

#include <arinc653/queueing.h>
#include <core/partition.h>
#include <core/thread.h>
#include <libc/stdio.h>
#ifdef POK_QUEUE_INIT_SEND_TEST
#include "../../middleware-queueing/local_impl/apex-init-send-check.h"
#include <core/shutdown.h>
#endif

static QUEUING_PORT_ID_TYPE port;

static void send(void) {
#if defined(POK_QUEUE_RESTART_GRANT) || defined(POK_QUEUE_HANDLER_RECEIVE_TEST)
  /* Let the receiver open its destination before the first send. */
#ifdef POK_QUEUE_HANDLER_RECEIVE_TEST
  APEX_BYTE frame[] = {42, 43};
#else
  APEX_BYTE frame[] = {42};
#endif
  RETURN_CODE_TYPE rc;
  if (pok_thread_sleep(1000000) == POK_ERRNO_OK) {
    SEND_QUEUING_MESSAGE(port, frame, sizeof(frame), 0, &rc);
    if (rc != NO_ERROR)
      printf("[hm] queue send failed\n");
  } else {
    printf("[hm] queue sender sleep failed\n");
  }
#endif
  for (;;)
    ;
}

int main(void) {
#ifdef POK_QUEUE_HANDLER_SEND_TEST
  /* Leave the destination unopened so no window flush can free a slot. */
  for (;;)
    ;
#endif
  QUEUING_PORT_NAME_TYPE name = "dataout";
  uint32_t worker;
  RETURN_CODE_TYPE rc;
  pok_thread_attr_t attr = {.priority = 10, .entry = send};
  CREATE_QUEUING_PORT(name, 4, 2, SOURCE, FIFO, &port, &rc);
#ifdef POK_QUEUE_INIT_SEND_TEST
  if (rc == NO_ERROR && apex_init_send_check(port))
    printf("[hm] timed queue sends in initialization verified\n");
  else
    printf("[hm] timed queue sends in initialization failed\n");
#if defined(__i386__)
  pok_shutdown();
#endif
  for (;;)
    ;
#endif
  if (rc == NO_ERROR && pok_thread_create(&worker, &attr) == POK_ERRNO_OK)
    pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  printf("[hm] queue sender startup failed\n");
  return 0;
}
