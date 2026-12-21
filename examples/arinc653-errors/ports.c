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

#include <middleware/port.h>
#include <types.h>

static uint8_t sender_ports[] = {0};
static uint8_t receiver_ports[] = {1};
uint8_t pok_ports_nb_ports_by_partition[] = {1, 1};
#ifdef POK_QUEUE_HANDLER_SEND_TEST
uint8_t *pok_ports_by_partition[] = {receiver_ports, sender_ports};
#else
uint8_t *pok_ports_by_partition[] = {sender_ports, receiver_ports};
#endif
char *pok_ports_names[] = {"dataout", "datain"};
uint32_t pok_ports_names_max_len = sizeof("dataout") - 1;
uint8_t pok_ports_identifiers[] = {0, 1};
uint8_t pok_ports_nb_destinations[] = {1, 0};
uint8_t *pok_ports_destinations[] = {receiver_ports, NULL};
uint8_t pok_ports_kind[] = {POK_PORT_KIND_QUEUEING, POK_PORT_KIND_QUEUEING};
uint8_t pok_ports_nodes[] = {0, 0};
uint8_t pok_global_ports_to_local_ports[] = {0, 1};
uint8_t pok_local_ports_to_global_ports[] = {0, 1};
