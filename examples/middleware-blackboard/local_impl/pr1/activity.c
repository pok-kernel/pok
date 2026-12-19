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
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#include <arinc653/blackboard.h>
#endif
#include <libc/stdio.h>
#include <middleware/blackboard.h>

static pok_blackboard_id_t blackboard_id;

pok_ret_t init_channel(void) {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  BLACKBOARD_NAME_TYPE name = "myblackboard";
  BLACKBOARD_ID_TYPE id = -1;
  RETURN_CODE_TYPE rc;
  CREATE_BLACKBOARD(name, sizeof(simple_type), &id, &rc);
  smoke_check(rc == NO_ERROR && id == 0, "APEX blackboard creation");
  blackboard_id = id;
  APEX_BYTE payload[sizeof(simple_type)];
  MESSAGE_SIZE_TYPE length;
  CREATE_BLACKBOARD(name, sizeof(simple_type), &id, &rc);
  smoke_check(rc == NO_ACTION && id == blackboard_id,
              "APEX duplicate blackboard creation");
  length = 99;
  READ_BLACKBOARD(id, -2, payload, &length, &rc);
  smoke_check(rc == INVALID_PARAM && length == 99,
              "APEX invalid blackboard delay");
  READ_BLACKBOARD(id, 0, payload, &length, &rc);
  smoke_check(rc == NOT_AVAILABLE, "APEX empty blackboard without waiting");
  return POK_ERRNO_OK;
#else
  return pok_blackboard_create("myblackboard", 4, &blackboard_id);
#endif
}

void pinger_job(void) {
  int ret;
  simple_type data_source_request_var;

  printf("Debut premier thread\n");

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  unsigned int sent = 0;
#endif
  while (1) {
    do_ping_spg(&data_source_request_var);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    RETURN_CODE_TYPE rc;
    DISPLAY_BLACKBOARD(blackboard_id,
                       (MESSAGE_ADDR_TYPE)&data_source_request_var,
                       sizeof(data_source_request_var), &rc);
    smoke_check(rc == NO_ERROR, "APEX display");
    ret = POK_ERRNO_OK;
#else
    ret = pok_blackboard_display(blackboard_id, &data_source_request_var,
                                 sizeof(data_source_request_var));
#endif
    printf("Display blackboard value=%d, return=%d\n", data_source_request_var,
           ret);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
    smoke_check(ret == POK_ERRNO_OK, "producer write");
    if (++sent == 2)
      pok_thread_sleep(30000);
    else if (sent == 3)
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

  printf("Debut second thread\n");

#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
  unsigned int received = 0;
#endif
  while (1) {
    ret =
        pok_blackboard_read(blackboard_id, 0, &data_sink_request_var, &length);
    if (ret == 0) {
      ping_spg(data_sink_request_var);
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(length == sizeof(data_sink_request_var), "payload length");
      smoke_check(data_sink_request_var == 1, "latest blackboard value");
      printf("[local] persistent blackboard value %d\n", data_sink_request_var);
      if (++received == 2) {
        smoke_check(pok_blackboard_clear(blackboard_id) == POK_ERRNO_OK,
                    "blackboard clear");
        smoke_check(pok_blackboard_read(blackboard_id, 0,
                                        &data_sink_request_var,
                                        &length) == POK_ERRNO_EMPTY,
                    "blackboard empty after clear");
        printf("[local] blackboard empty after clear\n");
        RETURN_CODE_TYPE rc;
        MESSAGE_SIZE_TYPE apex_length;
        READ_BLACKBOARD(blackboard_id, 1000000,
                        (APEX_BYTE *)&data_sink_request_var, &apex_length, &rc);
        smoke_check(rc == TIMED_OUT, "empty blackboard timed read");
        READ_BLACKBOARD(blackboard_id, 200000000,
                        (APEX_BYTE *)&data_sink_request_var, &apex_length, &rc);
        smoke_check(rc == NO_ERROR &&
                        apex_length == sizeof(data_sink_request_var) &&
                        data_sink_request_var == 2,
                    "timed blackboard waiter woke on display");
        printf("[local] blackboard timeout and wakeup verified\n");
        pok_shutdown();
      }
#endif
    } else {
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
      smoke_check(0, "local receive");
#endif
      printf("No data to read on blackboard, return = %d\n", ret);
    }
#ifndef POK_LOCAL_MIDDLEWARE_SMOKE
    pok_thread_sleep(500000);
#endif
  }
}
