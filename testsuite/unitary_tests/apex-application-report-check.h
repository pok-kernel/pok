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

#ifndef POK_APEX_APPLICATION_REPORT_CHECK_H
#define POK_APEX_APPLICATION_REPORT_CHECK_H

#include <arinc653/error.h>
#include <types.h>

static inline bool_t apex_application_report_checks(void) {
  APEX_BYTE report[] = "[hm] application report\n";
  RETURN_CODE_TYPE rc;
  REPORT_APPLICATION_MESSAGE(report, 0, &rc);
  if (rc != INVALID_PARAM)
    return FALSE;
  REPORT_APPLICATION_MESSAGE(report, sizeof(report) - 1, &rc);
  return rc == NO_ERROR;
}

#endif
