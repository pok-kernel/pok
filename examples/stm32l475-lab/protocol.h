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

#ifndef STM32L475_LAB_PROTOCOL_H
#define STM32L475_LAB_PROTOCOL_H

enum {
#ifdef POK_LAB_FAST_CLOCK
  LAB_CORE_HZ = 16000000,
#else
  LAB_CORE_HZ = 4000000,
#endif
  LAB_ROW_BYTES = 24,
  LAB_IMAGE_BYTES = 8 * LAB_ROW_BYTES,
  LAB_RX_EMPTY = 256,
  LAB_RX_ERROR = 257,
  LAB_NO_UPDATE = 0,
  LAB_RECEIVE = 708,
  LAB_DISPLAY = 709,
  LAB_FIFO_DEPTH = 32,
  LAB_BATCH_UPDATES = 32,
  LAB_IDLE_ROWS = 1500, /* 3 seconds at one row every 2 ms */
};

/* The wire image is row-major RGB. An update packs a one-based component
 * index above the byte, reserving zero for "no update". */
static inline unsigned lab_parse(unsigned *next, unsigned event) {
  if (event == 0xff)
    *next = 0;
  else if (event == LAB_RX_ERROR)
    *next = LAB_IMAGE_BYTES;
  else if (event < 0xff && *next < LAB_IMAGE_BYTES) {
    ++*next;
    return (*next << 8) | event;
  }
  return LAB_NO_UPDATE;
}

static inline unsigned char lab_saver_byte(unsigned phase, unsigned row,
                                           unsigned component) {
  /* An animated RGB diagonal wave. A common phase is used for all 8 rows. */
  unsigned x = component / 3;
  unsigned color = component % 3;
  unsigned wave = (phase + 2 * x + 2 * row + 10 * color) & 31u;
  unsigned level = wave < 16 ? wave : 31 - wave;
  return (unsigned char)(level * level);
}

#endif
