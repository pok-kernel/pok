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

#include "../../../testsuite/unitary_tests/apex-application-report-check.h"
#include <arinc653/error.h>
#include <core/shutdown.h>

static void handler(void) {
  for (;;)
    asm volatile("nop");
}

int main(void) {
  RETURN_CODE_TYPE rc;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ERROR)
    return 1;
  CREATE_ERROR_HANDLER((SYSTEM_ADDRESS_TYPE)handler, 2048, &rc);
  if (rc != NO_ACTION)
    return 1;
  if (!apex_application_report_checks())
    return 1;
  pok_shutdown();
  return 0;
}
