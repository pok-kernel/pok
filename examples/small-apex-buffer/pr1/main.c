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

#include "../../../testsuite/unitary_tests/apex-buffer-capacity-check.h"
#include <arinc653/buffer.h>
#include <core/shutdown.h>
#include <libc/stdio.h>

char *pok_buffers_names[] = {"test", "wide"};

static int count_is(BUFFER_ID_TYPE id, MESSAGE_RANGE_TYPE count) {
  BUFFER_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  GET_BUFFER_STATUS(id, &status, &rc);
  return rc == NO_ERROR && status.NB_MESSAGE == count &&
         status.MAX_NB_MESSAGE == 2 && status.MAX_MESSAGE_SIZE == 4 &&
         status.WAITING_PROCESSES == 0;
}

int main(void) {
  BUFFER_NAME_TYPE name = "test";
  BUFFER_ID_TYPE id = -1;
  RETURN_CODE_TYPE rc;
  MESSAGE_SIZE_TYPE length;
  APEX_BYTE first[4] = {1, 2, 3, 4};
  APEX_BYTE second[4] = {5, 6, 7, 8};
  APEX_BYTE out[4] = {0};
  BUFFER_ID_TYPE found = -1;
  GET_BUFFER_ID(name, &found, &rc);
  if (rc != INVALID_CONFIG || found != -1)
    return 1;
  CREATE_BUFFER(name, 1024, 2, FIFO, &id, &rc);
  if (rc != INVALID_CONFIG || id != -1)
    return 1;
  CREATE_BUFFER(name, 4, 2, FIFO, &id, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_BUFFER(name, 4, 2, FIFO, &id, &rc);
  if (rc != NO_ACTION)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  APEX_BYTE oversized[sizeof(first) + 1] = {0};
  SEND_BUFFER(id, oversized, sizeof(oversized), 0, &rc);
  if (rc != INVALID_PARAM || !count_is(id, 0))
    return 1;
  SEND_BUFFER(id, first, sizeof(first), -2, &rc);
  if (rc != INVALID_PARAM || !count_is(id, 0))
    return 1;
  SEND_BUFFER(id, first, sizeof(first), 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  GET_BUFFER_ID(name, &found, &rc);
  if (rc != NO_ERROR || found != id || !count_is(id, 1))
    return 1;
  length = 99;
  RECEIVE_BUFFER(id, -2, out, &length, &rc);
  if (rc != INVALID_PARAM || length != 99 || out[0] != 0 || !count_is(id, 1))
    return 1;
  SEND_BUFFER(id + 256, second, sizeof(second), 0, &rc);
  if (rc != INVALID_PARAM)
    return 1;
  RECEIVE_BUFFER(id + 256, 0, out, &length, &rc);
  if (rc != INVALID_PARAM || !count_is(id, 1))
    return 1;
  SEND_BUFFER(id, second, sizeof(second), 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  if (!count_is(id, 2))
    return 1;
  SEND_BUFFER(id, first, sizeof(first), 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (!count_is(id, 1))
    return 1;
  if (rc != NO_ERROR || length != sizeof(first) || out[0] != 1 || out[3] != 4)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NO_ERROR || length != sizeof(second) || out[0] != 5 || out[3] != 8)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  if (!count_is(id, 0))
    return 1;
  SEND_BUFFER(id, first, 1, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  SEND_BUFFER(id, second, 3, 0, &rc);
  if (rc != NO_ERROR || !count_is(id, 2))
    return 1;
  SEND_BUFFER(id, first, 2, 0, &rc);
  if (rc != NOT_AVAILABLE)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NO_ERROR || length != 1 || out[0] != 1 || out[1] != 6)
    return 1;
  SEND_BUFFER(id, first + 1, 2, 0, &rc);
  if (rc != NO_ERROR)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NO_ERROR || length != 3 || out[0] != 5 || out[2] != 7 ||
      out[3] != 8)
    return 1;
  RECEIVE_BUFFER(id, 0, out, &length, &rc);
  if (rc != NO_ERROR || length != 2 || out[0] != 2 || out[1] != 3 ||
      out[2] != 7 || !count_is(id, 0))
    return 1;
  if (!check_apex_buffer_capacity())
    return 1;
  printf("[buffer] single-thread polling verified\n");
  pok_shutdown();
  return 1;
}
