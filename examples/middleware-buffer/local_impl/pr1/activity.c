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
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#include <arinc653/buffer.h>
#endif
#include <libc/stdio.h>
#include <middleware/buffer.h>

static pok_buffer_id_t buffer_id;

pok_ret_t init_channel(void) {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  BUFFER_NAME_TYPE name = "mybuffer";
  BUFFER_ID_TYPE id = -1;
  RETURN_CODE_TYPE rc;
  CREATE_BUFFER(name, sizeof(simple_type), 2, FIFO, &id, &rc);
  smoke_check(rc == NO_ERROR && id == 0, "APEX buffer creation");
  buffer_id = id;
  return POK_ERRNO_OK;
#else
  return pok_buffer_create("mybuffer", 8, 4, POK_QUEUEING_DISCIPLINE_FIFO,
                           &buffer_id);
#endif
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
        APEX_BYTE payload[sizeof(simple_type)] = {0};
        MESSAGE_SIZE_TYPE apex_length;
        RETURN_CODE_TYPE rc;
        RECEIVE_BUFFER(buffer_id, 0, payload, &apex_length, &rc);
        smoke_check(rc == NOT_AVAILABLE, "APEX empty buffer without waiting");
        pok_time_t before, after;
        smoke_check(pok_time_get(&before) == POK_ERRNO_OK, "buffer clock");
        RECEIVE_BUFFER(buffer_id, 1000000, payload, &apex_length, &rc);
        smoke_check(rc == TIMED_OUT, "APEX empty buffer timed wait");
        smoke_check(pok_time_get(&after) == POK_ERRNO_OK, "buffer clock");
        smoke_check(after - before >= 1000000 && after - before < 100000000,
                    "APEX buffer wait did not use nanoseconds");
        /* Two messages fill this fixture's eight-byte buffer. */
        for (unsigned i = 0; i < 2; ++i) {
          SEND_BUFFER(buffer_id, payload, sizeof(payload), 0, &rc);
          smoke_check(rc == NO_ERROR, "APEX buffer fill");
        }
        smoke_check(pok_time_get(&before) == POK_ERRNO_OK, "buffer clock");
        SEND_BUFFER(buffer_id, payload, sizeof(payload), 1000000, &rc);
        smoke_check(rc == TIMED_OUT, "APEX full buffer timed send");
        smoke_check(pok_time_get(&after) == POK_ERRNO_OK, "buffer clock");
        smoke_check(after - before >= 1000000 && after - before < 100000000,
                    "APEX buffer send did not use nanoseconds");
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
