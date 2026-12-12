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

"""Check board UART output and require successful semihosting shutdown."""

import subprocess
import sys

qemu, image, scenario = sys.argv[1:]
run = subprocess.run(
    [qemu, "-M", "b-l475e-iot01a", "-nographic", "-monitor", "none",
     "-icount", "shift=0,align=off,sleep=off",
     "-semihosting-config", "enable=on,target=native", "-kernel", image],
    capture_output=True, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
print(run.stderr, end="", file=sys.stderr)
expected = ["[hello] Hello from POK"]
if scenario.endswith("-schedule"):
    expected = ["[schedule] A", "[schedule] B", "[schedule] A resumed"]
observed = [line for line in run.stdout.splitlines()
            if line.startswith(("[hello]", "[schedule]"))]
if run.returncode != 0 or observed != expected:
    sys.exit(f"QEMU exit {run.returncode}: expected {expected}, got {observed}")
