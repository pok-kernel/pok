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
 *                                      Copyright (c) 2026 POK team
 */

#include <core/shutdown.h>

void __real_compute(void);
int runtime_probe(void);

void __wrap_compute(void) {
  if (runtime_probe() == '\n')
    __real_compute();
  pok_shutdown();
}
