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
#include <errno.h>
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#include <arinc653/queueing.h>
#endif
#include <libc/stdio.h>
#include <middleware/port.h>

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
  QUEUING_PORT_NAME_TYPE name = "datain";
  QUEUING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  GET_QUEUING_PORT_ID(name, &id, &rc);
  smoke_check(rc == NO_ERROR && id == port_pingme_data_sink,
              "lookup of configured queueing port");
#endif
  printf("Create port, return = %d\n", ret);

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  int empty_seen = 0;
  unsigned int received = 0;
#endif
  while (1) {
    ret = pok_port_queueing_receive(port_pingme_data_sink, 0,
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
      smoke_check(ret == POK_ERRNO_EMPTY && length == 0, "empty queue");
      if (!empty_seen) {
        printf("[local] empty queue without waiting\n");
        empty_seen = 1;
        /* Let two flushes accumulate so the test reads a real FIFO backlog. */
        pok_thread_sleep(80000);
      }
#else
      printf("No data to print, return = %d\n", ret);
#endif
    }
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    pok_thread_sleep(1000);
#else
    pok_thread_sleep(500000);
#endif
  }
}
