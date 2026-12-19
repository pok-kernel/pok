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
#include <libc/stdio.h>
#include <middleware/port.h>

static __attribute__((noreturn)) void finish(void) {
#if defined(__powerpc__) || defined(__sparc__)
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static pok_port_id_t port;

static void fail(void) {
  printf("[hm] sender setup or send failed\n");
  finish();
}

static void send_values(void) {
  // The receiver consumes 2 before faulting; 3 must survive the restart.
  for (int value = 2; value <= 3; ++value) {
    if (pok_port_queueing_send(port, &value, sizeof(value), 0) != POK_ERRNO_OK)
      fail();
  }
  // Keep the sender runnable until the receiver finishes the test.
  for (;;)
    ;
}

int main(void) {
  char name[] = "dataout";
  uint32_t thread;
  pok_thread_attr_t attr = {.priority = 10, .entry = send_values};

  if (pok_port_queueing_create(name, 128, POK_PORT_DIRECTION_OUT,
                               POK_QUEUEING_DISCIPLINE_FIFO,
                               &port) != POK_ERRNO_OK ||
      pok_thread_create(&thread, &attr) != POK_ERRNO_OK)
    fail();

  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
