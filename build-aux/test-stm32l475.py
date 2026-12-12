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

"""Check board UART output and check the semihosting exit status."""

import subprocess
import sys

qemu, image, scenario = sys.argv[1:]
run = subprocess.run(
    [qemu, "-M", "b-l475e-iot01a", "-nographic", "-monitor", "none",
     "-icount", "shift=0,align=off,sleep=off",
     "-semihosting-config", "enable=on,target=native,userspace=off", "-kernel", image],
    capture_output=True, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
print(run.stderr, end="", file=sys.stderr)
expected = ["[hello] Hello from POK"]
expected_status = 0
if scenario.endswith("-schedule"):
    expected = ["[schedule] A", "[schedule] B", "[schedule] A resumed"]
elif "-mpu-" in scenario:
    operation = "instruction" if scenario.endswith("-xn") else "data"
    expected = ["[schedule] A", "[schedule] B",
                f"POK MPU: partition {operation} fault", "POK Cortex-M4 fault"]
    expected_status = 1

observed = [line for line in run.stdout.splitlines()
            if line.startswith(("[hello]", "[schedule]", "POK MPU:", "POK Cortex-M4 fault"))]
if run.returncode != expected_status or observed != expected:
    sys.exit(f"QEMU exit {run.returncode} (expected {expected_status}): "
             f"expected {expected}, got {observed}")
