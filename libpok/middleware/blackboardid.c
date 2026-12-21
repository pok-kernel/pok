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
#ifdef POK_NEEDS_BLACKBOARDS

#include <errno.h>
#include <libc/string.h>
#include <middleware/blackboard.h>
#include <types.h>

extern pok_blackboard_t pok_blackboards[POK_CONFIG_NB_BLACKBOARDS];
extern char *pok_blackboards_names[POK_CONFIG_NB_BLACKBOARDS];

static pok_ret_t blackboard_id(char *name, pok_blackboard_id_t *id,
                               bool_t created_only) {
#ifdef POK_NEEDS_BLACKBOARD_SINGLE_THREAD_POLL
  created_only = TRUE;
#endif
  uint8_t n;

  for (n = 0; n < POK_CONFIG_NB_BLACKBOARDS; n++) {
    if (streq(name, pok_blackboards_names[n])) {
      if (created_only && !pok_blackboards[n].ready)
        return POK_ERRNO_EINVAL;
      *id = n;
      return POK_ERRNO_OK;
    }
  }

  return POK_ERRNO_EINVAL;
}

pok_ret_t pok_blackboard_id(char *name, pok_blackboard_id_t *id) {
  return blackboard_id(name, id, FALSE);
}

pok_ret_t pok_blackboard_id_apex(char *name, pok_blackboard_id_t *id) {
  return blackboard_id(name, id, TRUE);
}

#endif /* POK_NEEDS_BLACKBOARDS */
#endif
