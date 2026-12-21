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
 *                                      Copyright (c) 2007-2026 POK team
 */

#include <arinc653/partition.h>
#include <arinc653/process.h>
#include <arinc653/time.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/thread.h>
#include <libc/stdio.h>

static PROCESS_ID_TYPE worker_id;
static PROCESS_ID_TYPE peer_id;
static PROCESS_ID_TYPE sleep_stop_id;
static PROCESS_ID_TYPE sleep_resume_id;
static volatile bool_t peer_ran;
static volatile bool_t peer_should_sleep;
static volatile bool_t peer_entered_sleep;
static bool_t peer_long_wait;
static volatile bool_t priority_order_probe;
static volatile unsigned priority_order;

static PROCESS_ID_TYPE delayed_id;
static PROCESS_ID_TYPE periodic_id, overflow_id;
static volatile unsigned periodic_runs;
static SYSTEM_TIME_TYPE periodic_first, periodic_second;
static volatile bool_t delayed_ran;
static SYSTEM_TIME_TYPE delayed_release;

static void finish(void) {
#if defined(__sparc__) || defined(__powerpc__)
  /* The host runner stops QEMU after collecting the transcript. */
  for (;;)
    ;
#else
  pok_shutdown();
#endif
}

static void check(bool_t ok, const char *why) {
  if (!ok) {
    printf("[apex-process] %s\n", why);
    finish();
  }
}

static void peer(void) {
  if (priority_order_probe) {
    PROCESS_ID_TYPE self;
    RETURN_CODE_TYPE rc;
    GET_MY_ID(&self, &rc);
    check(rc == NO_ERROR, "identify priority-order peer");
    if (self == sleep_stop_id)
      priority_order = priority_order * 10 + 1;
    else if (self == sleep_resume_id)
      priority_order = priority_order * 10 + 2;
    else
      check(FALSE, "unexpected priority-order peer");
    STOP_SELF();
    check(FALSE, "priority-order peer STOP_SELF returned");
  }
  if (peer_should_sleep) {
    peer_entered_sleep = TRUE;
    if (peer_long_wait) {
      RETURN_CODE_TYPE rc;
      TIMED_WAIT(4294967296001LL, &rc);
      check(FALSE, "long APEX TIMED_WAIT returned before STOP");
    }
    check(pok_thread_sleep(100000) == POK_ERRNO_OK, "peer sleep");
  }
  peer_ran = TRUE;
  STOP_SELF();
  check(FALSE, "STOP_SELF returned");
}

static void native_thread(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  SET_PRIORITY(worker_id, 12, &rc);
  check(rc == NO_ERROR, "SET_PRIORITY for sleeping peer");
  GET_PROCESS_STATUS(worker_id, &status, &rc);
  check(rc == NO_ERROR && status.CURRENT_PRIORITY == 12 &&
            status.ATTRIBUTES.BASE_PRIORITY == 10,
        "SET_PRIORITY did not preserve base priority");
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "sleeping APEX process is not WAITING");
  SUSPEND(peer_id, &rc);
  check(rc == NO_ERROR && !peer_ran, "suspend of ready aperiodic peer");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "suspended peer is not WAITING");
  RESUME(peer_id, &rc);
  check(rc == NO_ERROR, "resume of suspended aperiodic peer");
  pok_thread_stop_self();
}

static void start_sleeping_peer(PROCESS_ID_TYPE sleeper) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  peer_should_sleep = TRUE;
  peer_entered_sleep = FALSE;
  peer_ran = FALSE;
  START(sleeper, &rc);
  check(rc == NO_ERROR, "start sleeping peer");
  check(pok_thread_sleep(15000) == POK_ERRNO_OK, "observer let peer sleep");
  GET_PROCESS_STATUS(sleeper, &status, &rc);
  check(rc == NO_ERROR && peer_entered_sleep && !peer_ran &&
            status.PROCESS_STATE == WAITING,
        "peer has not entered timer sleep");
}

static void check_sleeping_peer_lifecycle(void) {
  PROCESS_STATUS_TYPE status;
  RETURN_CODE_TYPE rc;
  start_sleeping_peer(sleep_stop_id);
  RESUME(sleep_stop_id, &rc);
  check(rc == NO_ACTION, "RESUME must not resume an unsuspended sleeper");
  SUSPEND(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "SUSPEND rejected a sleeping aperiodic peer");
  RESUME(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "RESUME rejected a suspended sleeper");
  GET_PROCESS_STATUS(sleep_stop_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "RESUME canceled a still-pending sleep");
  STOP(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "STOP rejected a sleeping aperiodic peer");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK, "wait past stopped deadline");
  GET_PROCESS_STATUS(sleep_stop_id, &status, &rc);
  check(rc == NO_ERROR && !peer_ran && status.PROCESS_STATE == DORMANT,
        "stopped sleeper woke at its old deadline");

  start_sleeping_peer(sleep_resume_id);
  SUSPEND(sleep_resume_id, &rc);
  check(rc == NO_ERROR, "suspend sleeper until after deadline");
  check(pok_thread_sleep(150000) == POK_ERRNO_OK,
        "wait past suspended deadline");
  GET_PROCESS_STATUS(sleep_resume_id, &status, &rc);
  check(rc == NO_ERROR && !peer_ran && status.PROCESS_STATE == WAITING,
        "suspended peer ran when only its sleep expired");
  RESUME(sleep_resume_id, &rc);
  check(rc == NO_ERROR, "resume sleeper after deadline");
  check(pok_thread_sleep(15000) == POK_ERRNO_OK,
        "observer let resumed peer run");
  check(peer_ran, "resumed sleeper did not run after expiry");

  peer_long_wait = TRUE;
  start_sleeping_peer(sleep_stop_id);
  STOP(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "STOP rejected a long APEX TIMED_WAIT");
  GET_PROCESS_STATUS(sleep_stop_id, &status, &rc);
  check(rc == NO_ERROR && !peer_ran && status.PROCESS_STATE == DORMANT,
        "stopped long APEX waiter was not DORMANT");
  peer_long_wait = FALSE;
}

static void delayed_peer(void) {
  RETURN_CODE_TYPE rc;
  GET_TIME(&delayed_release, &rc);
  check(rc == NO_ERROR, "delayed peer clock");
  delayed_ran = TRUE;
  STOP_SELF();
}

static void periodic_peer(void) {
  RETURN_CODE_TYPE rc;
  GET_TIME(&periodic_first, &rc);
  check(rc == NO_ERROR, "clock at first periodic release");
  periodic_runs = 1;
  PERIODIC_WAIT(&rc);
  check(rc == NO_ERROR, "periodic wait after normal-mode start");
  GET_TIME(&periodic_second, &rc);
  check(rc == NO_ERROR, "clock at second periodic release");
  periodic_runs = 2;
  STOP_SELF();
  check(FALSE, "periodic STOP_SELF returned");
}

static SYSTEM_TIME_TYPE startup_release;

static SYSTEM_TIME_TYPE marked_release_after(SYSTEM_TIME_TYPE now) {
  const SYSTEM_TIME_TYPE frame = 100000000;
  const SYSTEM_TIME_TYPE marked = 20000000;
  SYSTEM_TIME_TYPE phase = now;
  while (phase >= frame)
    phase -= frame;
  return now - phase + marked + (phase >= marked ? frame : 0);
}

static void check_periodic_start(SYSTEM_TIME_TYPE delay) {
  RETURN_CODE_TYPE rc;
  SYSTEM_TIME_TYPE before;
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "clock before periodic start");
  const SYSTEM_TIME_TYPE to_marked = marked_release_after(before) - before;
  periodic_runs = 0;
  if (delay == 0)
    START(periodic_id, &rc);
  else
    DELAYED_START(periodic_id, delay, &rc);
  check(rc == NO_ERROR, "NORMAL periodic start");
  RESUME(periodic_id, &rc);
  check(rc == INVALID_MODE, "RESUME must reject periodic processes");
  SUSPEND(periodic_id, &rc);
  check(rc == INVALID_MODE, "SUSPEND must reject periodic processes");
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(periodic_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "started periodic peer should wait for its first release");
  TIMED_WAIT(to_marked + delay + 230000000, &rc);
  check(rc == NO_ERROR, "periodic observer sleep");
  const SYSTEM_TIME_TYPE expected = before + to_marked + delay;
  check(periodic_runs == 2 && periodic_first >= expected &&
            periodic_first - expected < 8000000 &&
            periodic_second - periodic_first >= 199000000,
        "periodic peer missed the marked window or subsequent release");
}

static void worker(void) {
  RETURN_CODE_TYPE rc;
  PROCESS_ATTRIBUTE_TYPE late = {
      .ENTRY_POINT = worker,
      .BASE_PRIORITY = 10,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = 2048,
      .DEADLINE = SOFT,
      .NAME = "late",
  };
  PROCESS_ID_TYPE rejected_id = -1;
  CREATE_PROCESS(&late, &rejected_id, &rc);
  check(rc == INVALID_MODE && rejected_id == -1,
        "CREATE_PROCESS in NORMAL must not change the output ID");
  PROCESS_ID_TYPE id = -1;
  GET_MY_ID(&id, &rc);
  check(rc == NO_ERROR && id == worker_id, "GET_MY_ID returned a native ID");
  STOP(id, &rc);
  check(rc == INVALID_PARAM, "STOP must reject the calling process");
  RESUME(id, &rc);
  check(rc == INVALID_PARAM, "RESUME must reject the calling process");
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == RUNNING,
        "executing APEX process is not RUNNING");
  check(status.DEADLINE_TIME == INFINITE_TIME_VALUE,
        "startup START must preserve the infinite deadline");
  check(status.ATTRIBUTES.ENTRY_POINT == worker,
        "GET_PROCESS_STATUS changed the accepted entry point");
  GET_PROCESS_STATUS(-1, &status, &rc);
  check(rc == INVALID_PARAM && status.PROCESS_STATE == RUNNING &&
            status.ATTRIBUTES.ENTRY_POINT == worker &&
            status.DEADLINE_TIME == INFINITE_TIME_VALUE,
        "invalid process ID changed status output");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK, "worker sleep");
  check(peer_ran, "resumed aperiodic peer did not execute");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "peer did not become DORMANT after STOP_SELF");
  peer_ran = FALSE;
  START(peer_id, &rc);
  check(rc == NO_ERROR, "restart peer before STOP");
  STOP(peer_id, &rc);
  check(rc == NO_ERROR, "stop ready aperiodic peer");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "peer did not become DORMANT after STOP");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK, "observer sleep");
  check(!peer_ran, "stopped peer executed");
  START(peer_id, &rc);
  check(rc == NO_ERROR, "restart peer before SUSPEND and STOP");
  SUSPEND(peer_id, &rc);
  check(rc == NO_ERROR, "suspend the restarted peer");
  STOP(peer_id, &rc);
  check(rc == NO_ERROR, "STOP must accept an already suspended peer");
  GET_PROCESS_STATUS(peer_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "stopped suspended peer is not DORMANT");
  TIMED_WAIT(3000000, &rc);
  check(rc == NO_ERROR && !peer_ran, "stopped suspended peer executed");
  check_sleeping_peer_lifecycle();
  priority_order_probe = TRUE;
  START(sleep_stop_id, &rc);
  check(rc == NO_ERROR, "start first READY priority peer");
  START(sleep_resume_id, &rc);
  check(rc == NO_ERROR, "start second READY priority peer");
  SET_PRIORITY(sleep_stop_id, 3, &rc);
  check(rc == NO_ERROR && priority_order == 0, "reapply READY peer priority");
  TIMED_WAIT(5000000, &rc);
  check(rc == NO_ERROR && priority_order == 21,
        "SET_PRIORITY must move a READY peer behind its equal-priority peer");
  priority_order_probe = FALSE;
  SYSTEM_TIME_TYPE before;
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "delayed start clock");
  DELAYED_START(delayed_id, 2000000, &rc);
  check(rc == NO_ERROR, "arm delayed start before STOP");
  SUSPEND(delayed_id, &rc);
  check(rc == NO_ERROR, "SUSPEND of pending delayed start");
  SUSPEND(delayed_id, &rc);
  check(rc == NO_ACTION, "repeat SUSPEND of pending delayed start");
  RESUME(delayed_id, &rc);
  check(rc == NO_ERROR, "RESUME of suspended delayed start");
  GET_PROCESS_STATUS(delayed_id, &status, &rc);
  check(rc == NO_ERROR && !delayed_ran && status.PROCESS_STATE == WAITING,
        "RESUME released a process before its delayed start");
  STOP(delayed_id, &rc);
  check(rc == NO_ERROR, "STOP must cancel the first release");
  TIMED_WAIT(4000000, &rc);
  check(rc == NO_ERROR && !delayed_ran, "canceled first release ran");
  GET_PROCESS_STATUS(delayed_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "canceled first release did not stay DORMANT");
  STOP(delayed_id, &rc);
  check(rc == NO_ACTION, "STOP of canceled process must return NO_ACTION");
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "clock before rearming delayed start");
  DELAYED_START(delayed_id, 2000000, &rc);
  check(rc == NO_ERROR, "positive delayed start");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK,
        "delayed start observer sleep");
  check(delayed_ran, "2 ms delayed peer did not execute");
  check(delayed_release - before >= 2000000 &&
            delayed_release - before < 20000000,
        "delayed start used incorrect time units");
  delayed_ran = FALSE;
  DELAYED_START(delayed_id, 2000000, &rc);
  check(rc == NO_ERROR, "delayed start before expiry test");
  SUSPEND(delayed_id, &rc);
  check(rc == NO_ERROR, "suspend delayed start across its release");
  TIMED_WAIT(6000000, &rc);
  check(rc == NO_ERROR && !delayed_ran,
        "suspended process ran at the delayed release");
  GET_PROCESS_STATUS(delayed_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "expired suspended delayed start was not WAITING");
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "clock before resuming the expired start");
  RESUME(delayed_id, &rc);
  check(rc == NO_ERROR, "resume expired delayed start");
  TIMED_WAIT(6000000, &rc);
  check(rc == NO_ERROR && delayed_ran && delayed_release >= before,
        "expired delayed start did not run after RESUME");
  peer_should_sleep = FALSE;
  peer_ran = FALSE;
  START(peer_id, &rc);
  check(rc == NO_ERROR, "restart dormant peer");
  check(pok_thread_sleep(20000) == POK_ERRNO_OK,
        "observer let restarted peer run");
  check(peer_ran, "restarted peer did not enter its entry point");
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "clock before periodic delayed start");
  START(overflow_id, &rc);
  check(rc == INVALID_CONFIG, "START must reject deadline overflow");
  DELAYED_START(overflow_id, 2000000, &rc);
  check(rc == INVALID_CONFIG, "DELAYED_START must reject deadline overflow");
  DELAYED_START(overflow_id, 4294967296001LL, &rc);
  check(rc == INVALID_CONFIG, "wide delay must reach deadline overflow check");
  DELAYED_START(delayed_id, 4294967296001LL, &rc);
  check(rc == NO_ERROR, "valid delay above native microsecond range");
  GET_PROCESS_STATUS(delayed_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == WAITING,
        "wide delayed start did not wait");
  GET_PROCESS_STATUS(overflow_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "overflowing start changed process state");
  GET_TIME(&before, &rc);
  check(rc == NO_ERROR, "clock before checking startup release");
  if (before < startup_release + 230000000) {
    TIMED_WAIT(startup_release + 230000000 - before, &rc);
    check(rc == NO_ERROR, "wait for periodic startup releases");
  }
  check(periodic_runs == 2 && periodic_first >= startup_release &&
            periodic_first - startup_release < 8000000 &&
            periodic_second - periodic_first >= 199000000,
        "initialization START missed the marked window or subsequent release");
  DELAYED_START(periodic_id, 200000000, &rc);
  check(rc == INVALID_PARAM, "periodic delay equal to its period");
  check_periodic_start(2000000);
  check_periodic_start(0);
  printf("[apex-process] Public process identity verified\n");
  finish();
}

int main(void) {
  uint32_t native_id;
  pok_thread_attr_t attr = {.entry = native_thread, .priority = 5};
  check(pok_thread_create(&native_id, &attr) == POK_ERRNO_OK, "native create");

  PROCESS_ATTRIBUTE_TYPE process = {
      .ENTRY_POINT = worker,
      .BASE_PRIORITY = 10,
      .PERIOD = -2,
      .TIME_CAPACITY = -3,
      .STACK_SIZE = 1536,
      .DEADLINE = SOFT,
      .NAME = "worker",
  };
  RETURN_CODE_TYPE rc;
  PARTITION_STATUS_TYPE partition;
  GET_PARTITION_STATUS(&partition, &rc);
  check(rc == NO_ERROR && partition.PERIOD == 100000000,
        "partition period must not report the major frame");
  check(partition.DURATION == 100000000,
        "partition duration must report allocation per period");
  static const SYSTEM_TIME_TYPE invalid_times[][2] = {
      {0, 0},
      {400000000, 400000001},
  };
  for (unsigned int i = 0; i < sizeof(invalid_times) / sizeof(invalid_times[0]);
       ++i) {
    PROCESS_ATTRIBUTE_TYPE bad = process;
    bad.PERIOD = invalid_times[i][0];
    bad.TIME_CAPACITY = invalid_times[i][1];
    PROCESS_ID_TYPE rejected_id = -1;
    CREATE_PROCESS(&bad, &rejected_id, &rc);
    check(rc == INVALID_PARAM && rejected_id == -1,
          "invalid process timing changed result or output");
  }
  static const STACK_SIZE_TYPE invalid_stacks[] = {0, 0xffffffffu};
  for (unsigned int i = 0;
       i < sizeof(invalid_stacks) / sizeof(invalid_stacks[0]); ++i) {
    PROCESS_ATTRIBUTE_TYPE bad = process;
    bad.STACK_SIZE = invalid_stacks[i];
    PROCESS_ID_TYPE rejected_id = -1;
    CREATE_PROCESS(&bad, &rejected_id, &rc);
    check(rc == INVALID_PARAM && rejected_id == -1,
          "invalid stack size changed result or output");
  }
  PROCESS_ID_TYPE id = -1;
  GET_PROCESS_ID(&process.NAME, &id, &rc);
  check(rc == INVALID_CONFIG && id == -1, "uncreated process name lookup");
  CREATE_PROCESS(&process, &worker_id, &rc);
  check(rc == NO_ERROR, "APEX CREATE_PROCESS");
  PROCESS_NAME_TYPE missing = "missing";
  GET_PROCESS_ID(&missing, &id, &rc);
  check(rc == INVALID_CONFIG && id == -1, "unknown process name lookup");
  GET_PROCESS_ID(&process.NAME, &id, &rc);
  check(rc == NO_ERROR && id == worker_id, "APEX GET_PROCESS_ID");
  PROCESS_STATUS_TYPE status;
  GET_PROCESS_STATUS(worker_id, &status, &rc);
  check(rc == NO_ERROR && status.ATTRIBUTES.BASE_PRIORITY == 10 &&
            status.ATTRIBUTES.NAME[0] == 'w',
        "APEX GET_PROCESS_STATUS attributes");
  check(status.ATTRIBUTES.DEADLINE == SOFT, "APEX status changed SOFT to HARD");
  check(status.ATTRIBUTES.PERIOD == INFINITE_TIME_VALUE &&
            status.ATTRIBUTES.TIME_CAPACITY == INFINITE_TIME_VALUE,
        "negative process durations must be reported as infinite");
  check(status.ATTRIBUTES.STACK_SIZE == process.STACK_SIZE,
        "APEX status must report the accepted stack request");
  check(status.PROCESS_STATE == DORMANT, "new APEX process is not DORMANT");
  START(worker_id, &rc);
  check(rc == NO_ERROR, "APEX START");
  PROCESS_ATTRIBUTE_TYPE observer_peer = {
      .ENTRY_POINT = peer,
      .BASE_PRIORITY = 3,
      .PERIOD = INFINITE_TIME_VALUE,
      .TIME_CAPACITY = INFINITE_TIME_VALUE,
      .STACK_SIZE = POK_DEFAULT_STACK_SIZE,
      .DEADLINE = SOFT,
      .NAME = "peer",
  };
  CREATE_PROCESS(&observer_peer, &peer_id, &rc);
  check(rc == NO_ERROR, "create aperiodic peer");
  START(peer_id, &rc);
  check(rc == NO_ERROR, "start aperiodic peer");
  observer_peer.NAME[0] = 's';
  CREATE_PROCESS(&observer_peer, &sleep_stop_id, &rc);
  check(rc == NO_ERROR, "create timer stop peer");
  observer_peer.NAME[0] = 'r';
  CREATE_PROCESS(&observer_peer, &sleep_resume_id, &rc);
  check(rc == NO_ERROR, "create timer resume peer");
  process.ENTRY_POINT = delayed_peer;
  process.BASE_PRIORITY = 12;
  process.NAME[0] = 'd';
  CREATE_PROCESS(&process, &delayed_id, &rc);
  check(rc == NO_ERROR, "create delayed peer");
  process.ENTRY_POINT = periodic_peer;
  process.PERIOD = 200000001;
  process.NAME[0] = 'p';
  PROCESS_ID_TYPE nonmultiple = -1;
  CREATE_PROCESS(&process, &nonmultiple, &rc);
  check(rc == INVALID_CONFIG && nonmultiple == -1,
        "process period must be a multiple of the configured partition period");
  process.PERIOD = 200000000;
  CREATE_PROCESS(&process, &periodic_id, &rc);
  check(rc == NO_ERROR, "create periodic delayed peer");
  process.PERIOD = INFINITE_TIME_VALUE;
  process.TIME_CAPACITY = 0x7fffffffffffffffLL;
  process.NAME[0] = 'o';
  CREATE_PROCESS(&process, &overflow_id, &rc);
  check(rc == NO_ERROR, "create finite-capacity overflow probe");
  DELAYED_START(overflow_id, 2000000, &rc);
  check(rc == NO_ERROR, "arm overflow probe during initialization");
  STOP(overflow_id, &rc);
  check(rc == NO_ERROR, "STOP must cancel a start during initialization");
  GET_PROCESS_STATUS(overflow_id, &status, &rc);
  check(rc == NO_ERROR && status.PROCESS_STATE == DORMANT,
        "canceled startup probe is not DORMANT");
  STOP(overflow_id, &rc);
  check(rc == NO_ACTION, "STOP of startup DORMANT process must be NO_ACTION");
  START(periodic_id, &rc);
  check(rc == NO_ERROR, "schedule periodic START during initialization");
  SYSTEM_TIME_TYPE before_normal;
  GET_TIME(&before_normal, &rc);
  check(rc == NO_ERROR, "clock before entering NORMAL");
  startup_release = marked_release_after(before_normal);
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}
