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
#include <middleware/port.h>

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#define SAMPLE_REFRESH_NS 30000000
#else
#define SAMPLE_REFRESH_NS 3000000000U
#endif

static pok_port_id_t port_pingme_data_sink;

void pingme_job(void) {
  simple_type data_sink_request_var = 0;
  int ret;
  pok_port_size_t length;
  bool_t valid;
  ret = pok_port_sampling_create("datain", 4, POK_PORT_DIRECTION_IN,
                                 SAMPLE_REFRESH_NS, &port_pingme_data_sink);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  smoke_check(ret == POK_ERRNO_OK, "receiver port creation");
#endif
  printf("Create port, id = %d , return = %d\n", port_pingme_data_sink, ret);

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  int fresh_seen = 0;
#endif
  while (1) {
    ret = pok_port_sampling_read(port_pingme_data_sink, &data_sink_request_var,
                                 &length, &valid);
    if (ret == 0) {
      ping_spg(data_sink_request_var);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(length == sizeof(data_sink_request_var), "payload length");
      smoke_check(data_sink_request_var == 4, "sampling returns latest write");
      if (valid && !fresh_seen) {
        printf("[local] fresh sample %d\n", data_sink_request_var);
        fresh_seen = 1;
      } else if (!valid) {
        smoke_check(fresh_seen, "sample was fresh before expiring");
        printf("[local] stale sample %d\n", data_sink_request_var);
        pok_shutdown();
      }
#endif
    } else {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(ret == POK_ERRNO_EMPTY && length == 0 && !valid &&
                      !fresh_seen,
                  "empty sampling port");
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
