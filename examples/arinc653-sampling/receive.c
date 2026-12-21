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

#ifdef POK_SPAR_APEX_SAMPLING_STATUS_TEST
#include <arinc653/sampling.h>
#endif
#ifdef POK_SAMPLING_SMOKE_TEST
#include <core/shutdown.h>
#endif
#include <libc/stdio.h>
#include <types.h>

void user_receive(int t) {
  printf("I receive value %d\n", t);
#ifdef POK_SAMPLING_SMOKE_TEST
#ifdef POK_SPAR_APEX_SAMPLING_STATUS_TEST
  SAMPLING_PORT_NAME_TYPE name = "pr2_pdatain";
  SAMPLING_PORT_ID_TYPE id;
  RETURN_CODE_TYPE rc;
  SAMPLING_PORT_STATUS_TYPE status;
  GET_SAMPLING_PORT_ID(name, &id, &rc);
  if (rc != NO_ERROR)
    pok_shutdown();
  GET_SAMPLING_PORT_STATUS(id, &status, &rc);
  if (rc != NO_ERROR || status.REFRESH_PERIOD != 25000000 ||
      status.MAX_MESSAGE_SIZE != sizeof(t) ||
      status.PORT_DIRECTION != DESTINATION || status.LAST_MSG_VALIDITY != VALID)
    pok_shutdown();
#endif
  printf("[smoke] received %d\n", t);
  pok_shutdown();
#endif
}
