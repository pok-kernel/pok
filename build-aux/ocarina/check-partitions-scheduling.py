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

"""Check the generated RMS/RR deployment and two major frames of activity."""

import re
import sys
from pathlib import Path


def require(condition, message):
    if not condition:
        sys.exit(message)


deployment = Path(sys.argv[1]).read_text()
defines = dict(re.findall(r"^#define (\w+) (.+)$", deployment, re.M))
for name, value in {
    "PARTITIONS_SCHEDULER": "{POK_SCHED_RMS,POK_SCHED_RR}",
    "SCHEDULING_SLOTS": "{2000000000,2000000000}",
    "SCHEDULING_SLOTS_ALLOCATION": "{0,1}",
    "SCHEDULING_NBSLOTS": "2",
    "SCHEDULING_MAJOR_FRAME": "4000000000",
}.items():
    require("".join(defines.get("POK_CONFIG_" + name, "").split()) == value,
            f"Unexpected deployment: {name} (expected {value})")

serial = Path(sys.argv[2]).read_text(errors="replace")
require("POK kernel initialized" in serial.splitlines(), "Kernel did not boot")
require(not re.search(r"FATAL ERROR|Assertion .* failed|ASSERTION FAILED", serial),
        "Guest reported a fatal error or assertion")
windows = [[], [], [], []]
previous = -1
for line in serial.splitlines():
    if not line.startswith("[schedule] "):
        continue
    event = re.fullmatch(r"\[schedule\] ([12]) ([12]) (\d+)", line)
    require(event, f"Malformed guest trace: {line}")
    part, task, ms = map(int, event.groups())
    require(ms >= previous, f"Guest clock ran backward: {line}")
    previous = ms
    window = ms // 2000
    require(part == window % 2 + 1, f"Activation outside its partition slot: {line}")
    if window < len(windows):
        windows[window].append((task, ms - window * 2000))

# Both jobs are initially runnable. RMS prefers the 100 ms task even though it
# was created second; RR starts with task 1 (the 300 ms task).
for window, first in [(0, 2), (1, 1)]:
    first_tasks = list(dict.fromkeys(task for task, _ in windows[window]))[:2]
    require(first_tasks == [first, 3 - first],
            f"Unexpected initial dispatch order in partition {window + 1}: {first_tasks}")

for window, events in enumerate(windows):
    # Ignore catch-up releases at slot entry. Require periodic activations
    # throughout the slot, allowing 25 ms of jitter and a few delayed releases.
    for task, period, minimum in [(1, 300, 4), (2, 100, 13)]:
        observed = [ms for which, ms in events if which == task]
        # Periodic releases are relative to boot, not the current slot.
        expected = [ms for ms in range(300, 1900)
                    if (window * 2000 + ms) % period == 0]
        matched = [due for due in expected if any(abs(ms - due) <= 25 for ms in observed)]
        require(len(matched) >= minimum and matched[-1] >= 1500,
                f"Window {window + 1}, task {task}: missing periodic releases ({matched})")

print("PowerPC PReP: verified RMS/RR dispatch and both slots across two major frames")
