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

"""Check the Cortex-M33 scheduling and MPU smoke test on QEMU AN521."""

import subprocess
import sys

qemu, image = sys.argv[1:]
run = subprocess.run(
    [qemu, "-M", "mps2-an521", "-nographic", "-monitor", "none", "-serial", "none",
     "-icount", "shift=0,align=off,sleep=off",
     "-semihosting-config", "enable=on,target=native,userspace=off", "-kernel", image],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
expected = [
    "[rp2350] A",
    "[rp2350] B",
    "POK fault: partition MPU data",
    "[rp2350] A resumed",
    "[rp2350] B restarted cold; PASS",
]
observed = [line for line in run.stdout.splitlines()
            if line.startswith(("[rp2350]", "POK fault:", "POK Cortex-M33 fault"))]
if run.returncode != 0 or observed != expected:
    sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
