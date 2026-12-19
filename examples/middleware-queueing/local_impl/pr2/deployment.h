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

#ifndef __POK_USER_GENERATED_DEPLOYMENT_H_
#define __POK_USER_GENERATED_DEPLOYMENT_H_

#ifdef POK_APEX_FRAMED_QUEUE_TEST
#define POK_CONFIG_NB_THREADS 3
#else
#define POK_CONFIG_NB_THREADS 1
#endif

#define POK_NEEDS_MIDDLEWARE 1

#define POK_NEEDS_PORTS_QUEUEING 1
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#define POK_NEEDS_ARINC653_QUEUEING 1
#endif

#define POK_NEEDS_LIBC_STDIO 1
#define POK_NEEDS_TIME 1

#endif
