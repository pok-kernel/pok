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

#include "../../../local-middleware-smoke.h"
#include "subprograms.h"
#include "types.h"
#include <core/thread.h>
#include <core/time.h>
#include <errno.h>
#include <libc/stdio.h>
#include <middleware/port.h>

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#define RECEIVE_TIMEOUT_NS 5000000
#else
#define RECEIVE_TIMEOUT_NS 250000000
#endif

static pok_port_id_t port_pingme_data_sink;

void pingme_job(void) {
  simple_type data_sink_request_var;
  int ret;
  pok_port_size_t length;

  ret = pok_port_queueing_create("datain", 8, POK_PORT_DIRECTION_IN,
                                 POK_QUEUEING_DISCIPLINE_FIFO,
                                 &port_pingme_data_sink);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  smoke_check(ret == POK_ERRNO_OK, "receiver port creation");
#endif
  printf("P2T1: Create port, return = %d\n", ret);

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  int empty_seen = 0;
  unsigned int received = 0;
#endif
  while (1) {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    pok_time_t before;
    smoke_check(pok_time_get(&before) == POK_ERRNO_OK, "read guest clock");
#endif
    ret = pok_port_queueing_receive(port_pingme_data_sink, RECEIVE_TIMEOUT_NS,
                                    sizeof(data_sink_request_var),
                                    &data_sink_request_var, &length);

    if (ret == POK_ERRNO_OK) {
      ping_spg(data_sink_request_var);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(length == sizeof(data_sink_request_var), "payload length");
      smoke_check(empty_seen && data_sink_request_var == (int)received,
                  "queue FIFO order after initial empty receive");
      printf("[local] queue received %d\n", data_sink_request_var);
      if (++received == 3)
        pok_shutdown();
#endif
    } else {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(ret == POK_ERRNO_TIMEOUT && length == 0,
                  "timed receive status");
      if (!empty_seen) {
        pok_time_t after;
        smoke_check(pok_time_get(&after) == POK_ERRNO_OK, "read guest clock");
        smoke_check(after - before >= RECEIVE_TIMEOUT_NS &&
                        after - before <= 8000000,
                    "empty receive waited 5-8 ms");
        printf("[local] empty queue timed out in 5-8 ms\n");
        empty_seen = 1;
      }
#else
      printf("P2T1: RECEIVE ERROR, ret=%d\n", ret);
#endif
    }
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    pok_thread_sleep(1000);
#else
    pok_thread_sleep(500000);
#endif
  }
}
