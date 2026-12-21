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

#ifndef __POK_KERNEL_GENERATED_DEPLOYMENT_H_
#define __POK_KERNEL_GENERATED_DEPLOYMENT_H_

#define POK_NEEDS_TIME 1
#define POK_NEEDS_MIDDLEWARE 1
#define POK_NEEDS_DEBUG 1
#define POK_NEEDS_PORTS_QUEUEING 1

#if defined(POK_FRAMED_SENDER_TEST)
#define POK_CONFIG_NB_THREADS 8
#elif defined(POK_APEX_FRAMED_QUEUE_TEST)
#define POK_CONFIG_NB_THREADS 7
#else
#define POK_CONFIG_NB_THREADS 6
#endif
#define POK_CONFIG_NB_PARTITIONS 2

#if defined(POK_FRAMED_LARGE_SENDER)
#define POK_CONFIG_PARTITIONS_SIZE {256 * 1024, 128 * 1024}
#elif defined(POK_FRAMED_LARGE_RECEIVER)
/* The PReP process-control probes have archived receiver ELFs exceeding 128
 * KiB. */
#define POK_CONFIG_PARTITIONS_SIZE {128 * 1024, 256 * 1024}
#else
#define POK_CONFIG_PARTITIONS_SIZE {128 * 1024, 128 * 1024}
#endif
#if defined(POK_FRAMED_SENDER_TEST)
#define POK_CONFIG_PARTITIONS_NTHREADS {3, 3}
#elif defined(POK_APEX_FRAMED_QUEUE_TEST)
#define POK_CONFIG_PARTITIONS_NTHREADS {2, 3}
#else
#define POK_CONFIG_PARTITIONS_NTHREADS {2, 2}
#endif
#define POK_CONFIG_PARTITIONS_TIMESLICE {2000000000, 2000000000}

#if defined(POK_FRAMED_SENDER_EXPIRY_WINDOW)
#define POK_CONFIG_SCHEDULING_SLOTS {50000000, 20000000}
#define POK_CONFIG_SCHEDULING_MAJOR_FRAME 70000000
#elif defined(POK_LOCAL_MIDDLEWARE_SMOKE)
#define POK_CONFIG_SCHEDULING_SLOTS {20000000, 20000000}
#define POK_CONFIG_SCHEDULING_MAJOR_FRAME 40000000
#else
#define POK_CONFIG_SCHEDULING_SLOTS {2000000000, 2000000000}
#define POK_CONFIG_SCHEDULING_MAJOR_FRAME 4000000000
#endif
#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION {0, 1}
#define POK_CONFIG_SCHEDULING_NBSLOTS 2

#define POK_CONFIG_NB_PORTS 2

#define POK_CONFIG_NB_ALLPORTS 2

typedef enum { dataout = 0, datain = 1 } pok_ports_identifiers_t;

#define POK_NEEDS_CONSOLE 1
#define POK_NEEDS_GETTICK 1
#define POK_NEEDS_THREAD_SLEEP 1

#define POK_CONFIG_NB_GLOBAL_PORTS 2
#define POK_CONFIG_LOCAL_NODE 0
#define POK_CONFIG_PARTITIONS_PORTS {0, 1}
#define POK_CONFIG_APEX_QUEUEING_PORTS                                         \
  {                                                                            \
    {4, 2, POK_PORT_DIRECTION_OUT}, { 4, 2, POK_PORT_DIRECTION_IN }            \
  }

#endif
