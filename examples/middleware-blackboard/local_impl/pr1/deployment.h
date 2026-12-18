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

#define POK_NEEDS_DEBUG 1
#define POK_NEEDS_CONSOLE 1

#define POK_NEEDS_MIDDLEWARE 1
#define POK_NEEDS_BLACKBOARDS 1
#ifdef POK_LOCAL_MIDDLEWARE_SMOKE
#define POK_NEEDS_ARINC653_BLACKBOARD 1
#endif

#define POK_CONFIG_NB_BLACKBOARDS 1

#define POK_CONFIG_NB_THREADS 2

#define POK_NEEDS_LIBC_STDIO 1
#define POK_NEEDS_TIME 1

#endif
