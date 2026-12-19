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

"""Verify PERIODIC_WAIT rejects an aperiodic PReP consumer."""

from pathlib import Path
import sys

part = Path(sys.argv[1])
m=part / 'main.c'
v=m.read_text()
n='  tattr.PERIOD = 10000000ULL;'
assert v.count(n)==1
m.write_text(v.replace(n,'  tattr.PERIOD = INFINITE_TIME_VALUE;'))
p=part / 'activity.c'
s=p.read_text()
start=s.index('void* thr_consumer1_job')
s=s[:start]+s[start:].replace('PERIODIC_WAIT (&(ret));','TIMED_WAIT (10000000, &(ret));',1)

n='    if (ret == NO_ERROR)\n      sigada09__queued_buffer_consumer_spg (consumed_data_dvalue);'
assert s.count(n)==1
p.write_text('#include <libc/stdio.h>\n'+s.replace(n,'''    if (ret == NO_ERROR && consumed_data_dvalue == 1) {
      RETURN_CODE_TYPE rc;
      printf("[prep-aperiodic] entering PERIODIC_WAIT\\n");
      PERIODIC_WAIT(&rc);
      if (rc != INVALID_MODE) {
        printf("[prep-aperiodic] unexpected return %d\\n", rc); for (;;) {}
      }
      printf("[prep-aperiodic] INVALID_MODE verified\\n");
    }
'''+n))
