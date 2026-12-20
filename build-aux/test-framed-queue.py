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

"""Verify the shared framed-queue regression transcripts on Cortex-M and RV32."""

import subprocess
import sys

qemu, image, target, scenario = sys.argv[1:]
boards = {
    "stm32": ["-M", "b-l475e-iot01a"],
    "pico-arm": ["-M", "mps2-an521", "-serial", "none"],
    "hazard3": ["-M", "virt", "-bios", "none", "-serial", "stdio"],
}
machine = boards[target]
if target != "hazard3":
    machine += ["-semihosting-config", "enable=on,target=native,userspace=off"]

run = subprocess.run(
    [qemu, "-nographic", "-monitor", "none", *machine,
     "-icount", "shift=0,align=off,sleep=off", "-kernel", image],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
prefix = "[local] APEX queue "
if scenario == "yaml-framed-queue-restart-probe":
    protection = "PMP" if target == "hazard3" else "MPU"
    expected = [
        prefix + "waiter parked before cold restart",
        f"POK fault: partition {protection} data",
        prefix + "restart cleared waiter and endpoint",
    ]
else:
    expected = [prefix + "full-send timeout verified"]
    if scenario == "yaml-framed-queue-deadline-probe":
        expected.insert(0, prefix + "published before receive deadline")
        expected.append(prefix + "grant survived receiver dispatch delay")
    if scenario.startswith("yaml-framed-queue-sender-"):
        expected.append(prefix + "sender lifecycle verified")
    expected.append(prefix + "status, waiter and FIFO verified")

observed = [
    line for line in run.stdout.splitlines()
    if line.startswith(("[local]", "POK fault:", "POK Cortex-M",
                        "POK Hazard3 kernel fault"))
]
if run.returncode != 0 or observed != expected:
    sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
