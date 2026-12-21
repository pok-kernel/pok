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

#ifdef POK_NEEDS_MIDDLEWARE
#include <middleware/blackboard.h>
#include <middleware/buffer.h>

#ifdef POK_NEEDS_BUFFERS
pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];
char pok_buffers_data[POK_BUFFER_STORAGE_CAPACITY];
#ifdef POK_NEEDS_ARINC653_BUFFER
uint16_t pok_buffer_slot_lengths[POK_BUFFER_STORAGE_CAPACITY];
#endif
#endif

#ifdef POK_NEEDS_BLACKBOARDS
pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];
#if !defined(POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL) &&                       \
    !defined(POK_NEEDS_BLACKBOARD_BLOCKING)
const
#endif
    char pok_blackboards_data[1024];
#endif

#endif
