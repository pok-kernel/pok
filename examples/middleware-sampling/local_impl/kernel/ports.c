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

#include <middleware/port.h>
#include <types.h>

uint8_t pok_ports_nb_ports_by_partition[POK_CONFIG_NB_PARTITIONS] = {1, 1};

uint8_t pok_pr1_ports[1] = {dataout};

uint8_t pok_pr2_ports[1] = {datain};

uint8_t *pok_ports_by_partition[POK_CONFIG_NB_PARTITIONS] = {pok_pr1_ports,
                                                             pok_pr2_ports};

char *pok_ports_names[POK_CONFIG_NB_PORTS] = {"dataout", "datain"};

uint8_t pok_ports_identifiers[POK_CONFIG_NB_PORTS] = {dataout, datain};

uint8_t pok_ports_nb_destinations[POK_CONFIG_NB_PORTS] = {1, 0};

uint8_t pok_ports_dataout_destinations[1] = {datain};

uint8_t pok_ports_datain_destinations[0] = {};

uint8_t *pok_ports_destinations[POK_CONFIG_NB_PORTS] = {
    pok_ports_dataout_destinations, NULL};

uint8_t pok_ports_kind[POK_CONFIG_NB_PORTS] = {POK_PORT_KIND_SAMPLING,
                                               POK_PORT_KIND_SAMPLING};

uint32_t pok_ports_names_max_len = sizeof("dataout") - 1;
uint8_t pok_ports_nodes[] = {0, 0};
uint8_t pok_global_ports_to_local_ports[] = {dataout, datain};
uint8_t pok_local_ports_to_global_ports[] = {dataout, datain};
