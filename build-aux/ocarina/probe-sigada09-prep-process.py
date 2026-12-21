#                               POK header
#
# The following file is a part of the POK project. Any modification should
# be made according to the POK licence. You CANNOT use this file or a part
# of a file for your own project.
#
# For more information on the POK licence, please see our LICENCE FILE
#
# Please follow the coding guidelines described in doc/CODING_GUIDELINES
#
#                                      Copyright (c) 2026 POK team

"""Check APEX identity and status in the generated PowerPC consumer."""

from pathlib import Path
import sys

part = Path(sys.argv[1])
main=part / 'main.c'
m=main.read_text()
n='  tattr.DEADLINE = 10000000ULL;'
assert m.count(n)==1
m = m.replace(n, '  tattr.DEADLINE = SOFT;')
start = '  START (arinc_threads[3], &(ret));'
if m.count(start) != 1:
    sys.exit("Unexpected generated PReP consumer start")
main.write_text('#include <libc/stdio.h>\n#include <arinc653/partition.h>\n' + m.replace(start, r"""  PROCESS_STATUS_TYPE initial;
  if (ret != NO_ERROR) {
    printf("[prep-process] consumer creation failed\n");
    for (;;) {}
  }
  GET_PROCESS_STATUS(arinc_threads[3], &initial, &ret);
  if (ret != NO_ERROR || initial.PROCESS_STATE != DORMANT) {
    printf("[prep-process] consumer was not dormant before START\n");
    for (;;) {}
  }
  DELAYED_START(arinc_threads[3], INFINITE_TIME_VALUE, &ret);
  if (ret != INVALID_PARAM) {
    printf("[prep-process] invalid delayed start was not rejected\n");
    for (;;) {}
  }
  printf("[prep-process] dormant state and delayed-start rejection verified\n");
""" + start))
p=part / 'activity.c'
s=p.read_text()
n='    if (ret == NO_ERROR)\n      sigada09__queued_buffer_consumer_spg (consumed_data_dvalue);'
assert s.count(n)==1
observer = '''    if (waiting_probe == 1) {
      PROCESS_ID_TYPE consumer;
      PROCESS_NAME_TYPE name = "thr_consumer1";
      PROCESS_STATUS_TYPE status;
      RETURN_CODE_TYPE rc;
      GET_PROCESS_ID(&name, &consumer, &rc);
      if (rc != NO_ERROR) {
        printf("[prep-process] waiting observer lookup failed\\n"); for (;;) {}
      }
      GET_PROCESS_STATUS(consumer, &status, &rc);
      if (rc != NO_ERROR || status.PROCESS_STATE != WAITING) {
        printf("[prep-process] sleeping consumer is not WAITING\\n"); for (;;) {}
      }
      waiting_probe = 2;
      printf("[prep-process] waiting state verified\\n");
    }
'''
hook = '    sigada09__queued_buffer_producer_spg (&(consumed_data_dvalue));'
assert s.count(hook) == 2
s = s.replace(hook, observer + hook, 1)
p.write_text('#include <libc/stdio.h>\n#include <arinc653/partition.h>\n'
             'static volatile int waiting_probe;\n'+s.replace(n,'''    if (ret == NO_ERROR && consumed_data_dvalue == 1) {
      PROCESS_ID_TYPE self, expected;
      PROCESS_NAME_TYPE name = "thr_consumer1";
      PROCESS_STATUS_TYPE status;
      RETURN_CODE_TYPE rc;
      GET_PROCESS_ID(&name, &expected, &rc);
      if (rc != NO_ERROR) { printf("[prep-process] name lookup failed\\n"); for (;;) {} }
      GET_MY_ID(&self, &rc);
      if (rc != NO_ERROR || self != expected) { printf("[prep-process] self ID mismatch\\n"); for (;;) {} }
      GET_PROCESS_STATUS(self, &status, &rc);
      if (rc != NO_ERROR || status.ATTRIBUTES.BASE_PRIORITY != 1 ||
          status.ATTRIBUTES.NAME[0] != 't' || status.ATTRIBUTES.DEADLINE != SOFT ||
          status.PROCESS_STATE != RUNNING) {
        printf("[prep-process] process status mismatch\\n"); for (;;) {}
      }
      printf("[prep-process] identity and status verified\\n");
      PARTITION_STATUS_TYPE partition_status = {.IDENTIFIER = -1};
      GET_PARTITION_STATUS(&partition_status, &rc);
      if (rc != NO_ERROR || partition_status.IDENTIFIER != 2 ||
          partition_status.PERIOD != 500000000 || partition_status.DURATION != 100000000 ||
          partition_status.OPERATING_MODE != NORMAL) {
        printf("[prep-partition] partition status mismatch\\n"); for (;;) {}
      }
      printf("[prep-partition] partition status verified\\n");
      SYSTEM_TIME_TYPE before, after;
      
      GET_TIME(&before, &rc);
      if (rc != NO_ERROR) { printf("[prep-time] clock failed\\n"); for (;;) {} }
      
      TIMED_WAIT(-1, &rc);
      if (rc != INVALID_PARAM) {
        printf("[prep-time] negative delay was not rejected\\n"); for (;;) {}
      }
      TIMED_WAIT(0x7fffffffffffffffLL, &rc);
      if (rc != INVALID_PARAM) {
        printf("[prep-time] out-of-range delay was not rejected\\n"); for (;;) {}
      }
      printf("[prep-time] invalid delay rejection verified\\n");
      TIMED_WAIT(1, &rc);
      if (rc != NO_ERROR) { printf("[prep-time] TIMED_WAIT failed\\n"); for (;;) {} }
      GET_TIME(&after, &rc);
      if (rc != NO_ERROR || after <= before) {
        printf("[prep-time] positive delay was rounded to zero\\n"); for (;;) {}
      }
      printf("[prep-time] positive sub-microsecond delay verified\\n");
      PERIODIC_WAIT(&rc);
      if (rc != NO_ERROR) { printf("[prep-periodic] wait failed\\n"); for (;;) {} }
      GET_TIME(&before, &rc);
      if (rc != NO_ERROR) for (;;) {}
      PERIODIC_WAIT(&rc);
      if (rc != NO_ERROR) { printf("[prep-periodic] wait failed\\n"); for (;;) {} }
      GET_TIME(&after, &rc);
      if (rc != NO_ERROR || after - before < 9000000 || after - before > 11000000) {
        printf("[prep-periodic] release spacing mismatch: rc=%d elapsed_ns=%u\\n", rc, (unsigned)(after - before)); for (;;) {}
      }
      printf("[prep-periodic] consecutive releases verified\\n");
      waiting_probe = 1;
      TIMED_WAIT(45000000, &rc);
      if (rc != NO_ERROR || waiting_probe != 2) {
        printf("[prep-process] waiting observer did not run\\n"); for (;;) {}
      }
    }
'''+n))
