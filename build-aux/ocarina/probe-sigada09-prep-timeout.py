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

"""Measure a finite APEX buffer wait after the ordered PReP deliveries."""

import sys
from pathlib import Path

path = Path(sys.argv[1])
code = path.read_text()
producer = "    sigada09__queued_buffer_producer_spg (&(consumed_data_dvalue));"
consumer = "    if (ret == NO_ERROR)\n      sigada09__queued_buffer_consumer_spg (consumed_data_dvalue);"
if code.count(producer) != 2 or code.count(consumer) != 1:
    sys.exit("Unexpected generated PReP buffer activity")
code = "#include <libc/stdio.h>\nstatic volatile int timeout_probe_active;\n" + code
code = code.replace(producer, """    if (timeout_probe_active) {
      PERIODIC_WAIT (&(ret));
      continue;
    }
""" + producer)
probe = r"""    if (ret == NO_ERROR && consumed_data_dvalue == 1) {
      SYSTEM_TIME_TYPE before, after;
      RETURN_CODE_TYPE clock_ret, timed_ret;
      APEX_BYTE probe[sizeof(sigada09__integer_i)];
      MESSAGE_SIZE_TYPE probe_length;
      timeout_probe_active = 1;
      /* The existing producers may have queued more than two tokens. */
      for (unsigned i = 0; i < 64; ++i) {
        RECEIVE_BUFFER(consumed_data_id, 0, probe, &probe_length, &timed_ret);
        if (timed_ret != NO_ERROR) break;
      }
      if (timed_ret != NOT_AVAILABLE) {
        printf("[prep-buffer] could not establish an empty queue\n");
        for (;;) {}
      }
      GET_TIME(&before, &clock_ret);
      if (clock_ret != NO_ERROR) for (;;) {}
      RECEIVE_BUFFER(consumed_data_id, 1000000, probe, &probe_length, &timed_ret);
      GET_TIME(&after, &clock_ret);
      if (clock_ret != NO_ERROR || timed_ret != TIMED_OUT ||
          after - before < 1000000 || after - before >= 100000000) {
        printf("[prep-buffer] finite wait mismatch, return=%d, elapsed_ns_low=%u\n", timed_ret, (unsigned)(after-before));
        for (;;) {}
      }
      for (unsigned i = 0; i < 3; ++i) {
        SEND_BUFFER(consumed_data_id, probe, sizeof(probe), 0, &timed_ret);
        if (timed_ret != NO_ERROR) {
          printf("[prep-buffer] could not fill queue\n");
          for (;;) {}
        }
      }
      GET_TIME(&before, &clock_ret);
      if (clock_ret != NO_ERROR) for (;;) {}
      SEND_BUFFER(consumed_data_id, probe, sizeof(probe), 1000000, &timed_ret);
      GET_TIME(&after, &clock_ret);
      if (clock_ret != NO_ERROR || timed_ret != TIMED_OUT ||
          after - before < 1000000 || after - before >= 100000000) {
        printf("[prep-buffer] finite send mismatch, return=%d\n", timed_ret);
        for (;;) {}
      }
      printf("[prep-buffer] finite send verified\n");
      printf("[prep-buffer] finite wait verified\n");
    }
"""
path.write_text(code.replace(consumer, probe + consumer))
