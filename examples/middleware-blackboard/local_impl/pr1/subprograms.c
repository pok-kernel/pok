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

#include "subprograms.h"

void user_send(simple_type *);
void do_ping_spg(simple_type *data_source) { user_send(data_source); }

void user_receive(simple_type);
void ping_spg(simple_type data_source) { user_receive(data_source); }
