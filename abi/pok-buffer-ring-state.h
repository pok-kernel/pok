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
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_BUFFER_RING_STATE_H
#define POK_BUFFER_RING_STATE_H

#include <types.h>

/* Mutable ring metadata, separate from the payload and resource IDs. */
typedef struct {
  uint32_t off_b;
  uint32_t off_e;
  uint32_t message_count;
  uint32_t empty;
  uint32_t full;
} pok_buffer_ring_state_t;

#endif
