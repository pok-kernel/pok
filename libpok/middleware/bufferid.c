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
#ifdef POK_NEEDS_BUFFERS

#include <errno.h>
#include <libc/string.h>
#include <middleware/buffer.h>
#include <types.h>

extern pok_buffer_t pok_buffers[POK_CONFIG_NB_BUFFERS];
extern char *pok_buffers_names[POK_CONFIG_NB_BUFFERS];

static pok_ret_t buffer_id(char *name, pok_buffer_id_t *id,
                           bool_t created_only) {
  uint8_t n;

  for (n = 0; n < POK_CONFIG_NB_BUFFERS; n++) {
    if (streq(name, pok_buffers_names[n])) {
      if (created_only && !pok_buffers[n].ready)
        return POK_ERRNO_EINVAL;
      *id = n;

      return POK_ERRNO_OK;
    }
  }

  return POK_ERRNO_EINVAL;
}

pok_ret_t pok_buffer_id(char *name, pok_buffer_id_t *id) {
#ifdef POK_NEEDS_BUFFER_SINGLE_THREAD_POLL
  return buffer_id(name, id, TRUE);
#else
  return buffer_id(name, id, FALSE);
#endif
}

pok_ret_t pok_buffer_apex_id(char *name, pok_buffer_id_t *id) {
  return buffer_id(name, id, TRUE);
}

#endif /* POK_NEEDS_BUFFERS */
#endif
