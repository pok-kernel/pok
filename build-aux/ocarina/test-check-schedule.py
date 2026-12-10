#!/usr/bin/env python3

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

"""Exercise the schedule check with the unresolved case-study deployments."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


CHECKER = Path(__file__).with_name("check-schedule.py")


class CheckScheduleTest(unittest.TestCase):
    def run_check(self, slots, allocation, frame, partitions, *args, count=None):
        def initializer(items):
            return "{" + ", ".join(map(str, items)) + "}"

        with tempfile.TemporaryDirectory() as tmp:
            deployment = Path(tmp) / "deployment.h"
            source = (
                f"#define POK_CONFIG_NB_PARTITIONS {partitions}\n"
                f"#define POK_CONFIG_SCHEDULING_SLOTS {initializer(slots)}\n"
                f"#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION {initializer(allocation)}\n"
                f"#define POK_CONFIG_SCHEDULING_NBSLOTS {len(slots) if count is None else count}\n"
                f"#define POK_CONFIG_SCHEDULING_MAJOR_FRAME {frame}\n"
            )
            deployment.write_text(source)
            result = subprocess.run([sys.executable, CHECKER, deployment, *args],
                                    capture_output=True, text=True, check=False)
            self.assertEqual(deployment.read_text(), source)
            return result

    def test_pilot_overruns_frame(self):
        result = self.run_check([500] * 7, range(7), 1000, 7)
        self.assertEqual(result.returncode, 1)
        self.assertIn("slot durations total 3500 but major frame is 1000", result.stderr)

    def test_position_network_partition_missing(self):
        result = self.run_check([500, 500], [0, 1], 1000, 3, "--require-partition", "2")
        self.assertEqual(result.returncode, 1)
        self.assertIn("required partition IDs lack a slot: [2]", result.stderr)

    def test_integrated_overruns_frame(self):
        result = self.run_check([20] * 6, range(6), 100, 6)
        self.assertEqual(result.returncode, 1)
        self.assertIn("slot durations total 120 but major frame is 100", result.stderr)

    def test_sigada09_windows_fit(self):
        result = self.run_check([200, 200, 100], range(3), 500, 3)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_octal_initializer_is_not_read_as_decimal(self):
        result = self.run_check(["010"], [0], 10, 1)
        self.assertEqual(result.returncode, 1)
        self.assertIn("expected one decimal POK_CONFIG_SCHEDULING_SLOTS", result.stderr)

    def test_short_initializer(self):
        result = self.run_check([500, 500], [0], 1000, 2)
        self.assertEqual(result.returncode, 1)
        self.assertIn("slot count 2, durations 2, allocations 1", result.stderr)

    def test_invalid_partition(self):
        result = self.run_check([500], [2], 500, 2)
        self.assertEqual(result.returncode, 1)
        self.assertIn("contains an invalid partition ID", result.stderr)

    def test_unscheduled_partition_is_allowed_unless_required(self):
        result = self.run_check([500, 500], [0, 0], 1000, 2, "--require-partition", "0")
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
