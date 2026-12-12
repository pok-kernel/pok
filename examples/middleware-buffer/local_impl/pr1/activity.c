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
#include <libc/stdio.h>
#include <middleware/buffer.h>

static pok_buffer_id_t buffer_id;

pok_ret_t init_channel(void) {
  return pok_buffer_create("mybuffer", 8, 4, POK_QUEUEING_DISCIPLINE_FIFO,
                           &buffer_id);
}

void pinger_job(void) {
  int ret = 0;
  simple_type data_source_request_var;

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  unsigned int sent = 0;
#endif
  while (1) {
    do_ping_spg(&data_source_request_var);
    ret = pok_buffer_send(buffer_id, &data_source_request_var,
                          sizeof(data_source_request_var), 5000000);
    printf("buffer_send ret=%d\n", ret);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    smoke_check(ret == POK_ERRNO_OK, "producer write");
    if (++sent == 2)
      pok_thread_wait_infinite();
#else
    pok_thread_sleep(1000000);
#endif
  }
}

void pingme_job(void) {
  simple_type data_sink_request_var;
  int ret;
  pok_port_size_t length;

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  unsigned int received = 0;
#endif
  while (1) {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    const uint64_t timeout_ns = 0;
#else
    const uint64_t timeout_ns = 250000000;
#endif
    ret = pok_buffer_receive(buffer_id, timeout_ns, &data_sink_request_var,
                             &length);
    if (ret == 0) {
      ping_spg(data_sink_request_var);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(length == sizeof(data_sink_request_var), "payload length");
      smoke_check(data_sink_request_var == (int)received + 1,
                  "buffer FIFO order");
      printf("[local] buffer received %d\n", data_sink_request_var);
      if (++received == 2) {
        smoke_check(pok_buffer_receive(buffer_id, 0, &data_sink_request_var,
                                       &length) == POK_ERRNO_EMPTY,
                    "buffer empty after drain");
        printf("[local] buffer empty after drain\n");
        pok_shutdown();
      }
#endif
    } else {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(0, "local receive");
#endif
      printf("No data to read on buffer, return = %d\n", ret);
    }
#ifndef POK_LOCAL_MIDDLEWARE_SMOKE
    pok_thread_sleep(3000000);
#endif
  }
}
