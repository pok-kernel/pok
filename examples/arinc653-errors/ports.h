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

#define POK_NEEDS_PORTS_QUEUEING 1
#define POK_CONFIG_NB_PORTS 2
#define POK_CONFIG_NB_GLOBAL_PORTS 2
#define POK_CONFIG_LOCAL_NODE 0
#ifdef POK_QUEUE_HANDLER_SEND_TEST
#define POK_CONFIG_PARTITIONS_PORTS {1, 0}
#else
#define POK_CONFIG_PARTITIONS_PORTS {0, 1}
#endif
#define POK_CONFIG_APEX_QUEUEING_PORTS                                         \
  {                                                                            \
    {4, 2, POK_PORT_DIRECTION_OUT}, { 4, 2, POK_PORT_DIRECTION_IN }            \
  }
