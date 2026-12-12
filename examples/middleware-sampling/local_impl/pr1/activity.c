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
#include <libc/stdio.h>
#include <middleware/port.h>
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#define SAMPLE_REFRESH_NS 30000000
#else
#define SAMPLE_REFRESH_NS 3000000000U
#endif

static pok_port_id_t port_pinger_data_source_id;
void pinger_job(void) {
  int ret;
  simple_type data_source_request_var;
  ret =
      pok_port_sampling_create("dataout", 4, POK_PORT_DIRECTION_OUT,
                               SAMPLE_REFRESH_NS, &port_pinger_data_source_id);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  smoke_check(ret == POK_ERRNO_OK, "sender port creation");
#endif
  printf("Create port, id=%d,return=%d\n", port_pinger_data_source_id, ret);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  unsigned int sent = 0;
#endif
  while (1) {
    do_ping_spg(&data_source_request_var);
    ret = pok_port_sampling_write(port_pinger_data_source_id,
                                  &data_source_request_var,
                                  sizeof(data_source_request_var));
    if (ret != POK_ERRNO_OK) {
      printf("SEND ERROR\n");
    }
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    smoke_check(ret == POK_ERRNO_OK, "producer write");
    if (++sent == 2)
      pok_thread_wait_infinite();
#else
    pok_thread_sleep(2000000);
#endif
  }
}
