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

#include <gtypes.h>
#include <libc/stdio.h>

#ifdef POK_SIGADA09_CEILING_SMOKE_TEST
#include <core/shutdown.h>
#include <core/thread.h>

static unsigned int in_operation;

static unsigned int get_priority(void) {
  uint32_t tid;
  pok_thread_attr_t attr;
  if (pok_thread_id(&tid) != POK_ERRNO_OK ||
      pok_thread_status(tid, &attr) != POK_ERRNO_OK)
    __builtin_trap();
  return attr.priority;
}

void sigada09_check_restored(unsigned int base, unsigned int ceiling) {
  if (in_operation != ceiling || get_priority() != base) {
    printf("[ceiling] SIGAda09 priority check failed\n");
    pok_shutdown();
  }
  /* The highest-priority caller cannot demonstrate a boost. Wait for the
   * lower-priority caller to execute and return from its protected operation.
   */
  if (base < ceiling) {
    printf("[ceiling] SIGAda09 shared-data call boosted and restored\n");
    pok_shutdown();
  }
}
#endif

/*

void user_increment_shaded  (sigada09__shaded_i* mydata)
{
   printf("Increment shaded, value before increment   : %d\n", *mydata);
   *mydata = *mydata + 1;
   printf("Increment shaded, value after  increment   : %d\n", *mydata);
}
*/

void user_increment_black(sigada09__black_i *mydata) {
#ifdef POK_SIGADA09_CEILING_SMOKE_TEST
  in_operation = get_priority();
#endif
  printf("Increment black, value before increment    : %d\n", *mydata);
  *mydata = *mydata + 1;
  printf("Increment black, value after  increment    : %d\n", *mydata);
}

void user_print_infos() { printf("Informations from the infos thread\n"); }

/*
void user_decrement_shaded_and_black (sigada09__shaded_i* shaded_data,
sigada09__black_i* black_data)
{
   printf("Decrement shaded, value before increment   : %d\n", *shaded_data);
   *shaded_data = *shaded_data - 1;
   printf("Decrement shaded, value after  increment   : %d\n", *shaded_data);

   printf("Decrement black, value before increment    : %d\n", *black_data);
   *black_data = *black_data - 1;
   printf("Decrement black, value after  increment    : %d\n", *black_data);
}
*/

void user_play_black(sigada09__black_i *mydata) {
#ifdef POK_SIGADA09_CEILING_SMOKE_TEST
  in_operation = get_priority();
#endif
  printf("Play with black data, value before         : %d\n", *mydata);
}
