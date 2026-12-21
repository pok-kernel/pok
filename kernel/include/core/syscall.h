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

#ifndef __POK_SYSCALL_H__
#define __POK_SYSCALL_H__

#include <errno.h>
#include <types.h>

typedef enum {
  POK_SYSCALL_CONSWRITE = 10,
  POK_SYSCALL_GETCHAR = 11,
  POK_SYSCALL_GETTICK = 20,
  POK_SYSCALL_INT_NUMBER = 42,
  POK_SYSCALL_THREAD_CREATE = 50,
  POK_SYSCALL_THREAD_SLEEP_UNTIL = 51,
  POK_SYSCALL_THREAD_SLEEP = 52,
  POK_SYSCALL_THREAD_SUSPEND = 53,
  POK_SYSCALL_THREAD_RESTART = 54,
  POK_SYSCALL_THREAD_STOP = 55,
  POK_SYSCALL_THREAD_PERIOD = 56,
  POK_SYSCALL_THREAD_STOPSELF = 57,
  POK_SYSCALL_THREAD_ID = 58,
  POK_SYSCALL_THREAD_STATUS = 59,
  POK_SYSCALL_THREAD_SET_PRIORITY = 60,
  POK_SYSCALL_THREAD_RESUME = 61,
  POK_SYSCALL_THREAD_SUSPEND_TARGET = 62,
  // POK_SYSCALL_THREAD_DEADLINE                     =  63,
  // POK_SYSCALL_THREAD_STATE                        =  64,
  POK_SYSCALL_THREAD_DELAYED_START = 65,
  POK_SYSCALL_APEX_DELAYED_START = 66,
  POK_SYSCALL_APEX_THREAD_CREATE = 67,
  POK_SYSCALL_APEX_SET_PRIORITY = 68,
#ifdef POK_NEEDS_PORTS_SAMPLING
  POK_SYSCALL_MIDDLEWARE_SAMPLING_ID = 101,
  POK_SYSCALL_MIDDLEWARE_SAMPLING_READ = 102,
  POK_SYSCALL_MIDDLEWARE_SAMPLING_STATUS = 103,
  POK_SYSCALL_MIDDLEWARE_SAMPLING_WRITE = 104,
  POK_SYSCALL_MIDDLEWARE_SAMPLING_CREATE = 105,
  POK_SYSCALL_APEX_SAMPLING_ID = 106,
  POK_SYSCALL_APEX_SAMPLING_WRITE = 107,
  POK_SYSCALL_APEX_SAMPLING_CREATE = 108,
  POK_SYSCALL_APEX_SAMPLING_STATUS = 109,
  POK_SYSCALL_APEX_SAMPLING_READ = 122,
#endif
#ifdef POK_NEEDS_PORTS_QUEUEING
  POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE = 110,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND = 111,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE = 112,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_ID = 113,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS = 114,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_CREATE_FRAMED = 115,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_STATUS_FRAMED = 116,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_SEND_FRAMED = 117,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_RECEIVE_FRAMED = 118,
  POK_SYSCALL_MIDDLEWARE_QUEUEING_CLEAR_FRAMED = 119,
  POK_SYSCALL_APEX_QUEUEING_ID = 121,
#endif
#ifdef POK_NEEDS_MAC_ADDR
  POK_SYSCALL_MIDDLEWARE_NODE_MAC_ADDR = 120,
#endif
#ifdef POK_NEEDS_PORTS_VIRTUAL
  POK_SYSCALL_MIDDLEWARE_VIRTUAL_CREATE = 150,
  POK_SYSCALL_MIDDLEWARE_VIRTUAL_NB_DESTINATIONS = 151,
  POK_SYSCALL_MIDDLEWARE_VIRTUAL_DESTINATION = 152,
  POK_SYSCALL_MIDDLEWARE_VIRTUAL_GET_GLOBAL = 153,
  POK_SYSCALL_MIDDLEWARE_VIRTUAL_NODE = 154,
#endif
#if defined(POK_NEEDS_LOCKOBJECTS) || defined(POK_NEEDS_MUTEXES) ||            \
    defined(POK_NEEDS_SEMAPHORES) || defined(POK_NEEDS_EVENTS) ||              \
    defined(POK_NEEDS_BUFFERS) || defined(POK_NEEDS_BLACKBOARDS)
  POK_SYSCALL_LOCKOBJ_CREATE = 201,
  POK_SYSCALL_LOCKOBJ_OPERATION = 202,
#endif
  POK_SYSCALL_ERROR_HANDLER_CREATE = 301,
  POK_SYSCALL_ERROR_RAISE_APPLICATION_ERROR = 303,
  POK_SYSCALL_ERROR_GET = 304,
  POK_SYSCALL_ERROR_SOFTWARE_DIVIDE = 305,
  POK_SYSCALL_PARTITION_SET_MODE = 404,
  POK_SYSCALL_PARTITION_GET_ID = 405,
  POK_SYSCALL_PARTITION_GET_PERIOD = 406,
  POK_SYSCALL_PARTITION_GET_DURATION = 407,
  POK_SYSCALL_PARTITION_GET_LOCK_LEVEL = 408,
  POK_SYSCALL_PARTITION_GET_OPERATING_MODE = 409,
  POK_SYSCALL_PARTITION_GET_START_CONDITION = 410,
  POK_SYSCALL_PARTITION_GET_ASSIGNED_CORES = 411,
#ifdef POK_NEEDS_IO
  POK_SYSCALL_INB = 501,
  POK_SYSCALL_OUTB = 502,
#endif
#ifdef POK_NEEDS_PCI
  POK_SYSCALL_PCI_REGISTER = 601,
#endif
// Bellow, POK_NEEDS_PCI is kept for backward compatibility with code generators
#if (defined POK_NEEDS_RTL8029 || defined POK_NEEDS_PCI)
  POK_SYSCALL_RTL8929_READ = 701,
  POK_SYSCALL_RTL8929_POLL_AND_READ = 702,
  POK_SYSCALL_RTL8929_WRITE = 703,
  POK_SYSCALL_RTL8929_POLL = 704,
  POK_SYSCALL_RTL8929_CLEAR = 705,
  POK_SYSCALL_RTL8929_INIT = 706,
#endif
#if POK_NEEDS_SHUTDOWN
  POK_SYSCALL_SHUTDOWN = 707
#endif
} pok_syscall_id_t;

typedef struct {
  uint32_t nargs;
  uint32_t arg1;
  uint32_t arg2;
  uint32_t arg3;
  uint32_t arg4;
  uint32_t arg5;
} pok_syscall_args_t;

typedef struct {
  pok_partition_id_t partition;
  uint32_t thread;
  uint32_t base_addr;
} pok_syscall_info_t;

/**
 *  Function that performs the syscall. It is called by the
 *  architecture interruption handler.
 *
 *  @param syscall_id
 *  This param correspond to the syscal which should be performed.
 *  The list of available syscalls is available in
 *  the definition of the pok_syscall_id_t type
 *
 *  @param args
 *  Arguments of the syscall. It corresponds to data useful
 *  to perform the syscall.
 *
 *  @param infos
 *  Informations about the syscall: which partition/thread
 *  initiates the syscall, etc ...
 *
 *  @return
 *  Returns an error code, which is defined in include/errno.h
 */

pok_ret_t pok_core_syscall(const pok_syscall_id_t syscall_id,
                           const pok_syscall_args_t *args,
                           const pok_syscall_info_t *infos);

/*
 * Initiate syscalls.
 * This part is defined in low-level layers, each architecture/bsp
 * initiate the syscall in a different way.
 */
pok_ret_t pok_syscall_init();

#endif /* __POK_SYSCALL_H__ */
