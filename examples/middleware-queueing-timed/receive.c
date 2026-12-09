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

#include <libc/stdio.h>
#include <types.h>

#ifdef POK_TIMED_QUEUEING_SMOKE_TEST
#include <core/shutdown.h>
#include <core/time.h>
#include <middleware/port.h>

pok_ret_t smoke_receive(pok_port_id_t id, uint64_t timeout,
                        pok_port_size_t capacity, void *data,
                        pok_port_size_t *length) {
  static int timeout_seen;
  pok_time_t before, after;
  if (timeout_seen)
    return pok_port_queueing_receive(id, timeout, capacity, data, length);

  if (pok_time_get(&before) != POK_ERRNO_OK)
    pok_shutdown();
  pok_ret_t ret =
      pok_port_queueing_receive(id, timeout, capacity, data, length);
  if (pok_time_get(&after) != POK_ERRNO_OK)
    pok_shutdown();
  if (ret != POK_ERRNO_TIMEOUT || *length != 0 ||
      after - before < pok_time_milliseconds(4) ||
      after - before > pok_time_milliseconds(8)) {
    printf("[smoke] unexpected receive status %d after %u ns\n", ret,
           (unsigned int)(after - before));
    pok_shutdown();
  }
  printf("[smoke] empty receive timed out in 4-8 ms\n");
  timeout_seen = 1;
  return ret;
}
#endif

void user_receive(int t) {
  printf("P1T2: Receive value %d\n", t);
#ifdef POK_TIMED_QUEUEING_SMOKE_TEST
  static unsigned int received;
  printf("[smoke] received %d\n", t);
  if (++received == 3)
    pok_shutdown();
#endif
}
