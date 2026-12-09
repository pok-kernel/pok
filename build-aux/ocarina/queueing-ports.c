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

#include <types.h>

/* Ocarina v2021.1 does not emit this bound for the kernel's port syscalls. */
uint32_t pok_ports_names_max_len = sizeof("pr1_pdataout") - 1;
