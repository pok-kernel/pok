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

"""Adapt the pinned Ocarina output for the checked-in language examples."""

import re
import sys
from pathlib import Path


def replace(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        sys.exit(f"Unexpected Ocarina output: {path}: {old}")
    path.write_text(text.replace(old, new))


def guard_receives(path, expected_count):
    # Retry each input independently; a successful receive on the first
    # Simulink input must not be discarded while waiting on the second.
    text, count = re.subn(
        r"^    (ret = pok_port_queueing_receive [^\n]+;)\n"
        r"    ASSERT_RET_WITH_EXCEPTION\(ret, POK_ERRNO_EMPTY\);$",
        r"""    do {
      \1
      if (ret == POK_ERRNO_EMPTY || ret == POK_ERRNO_TIMEOUT)
        pok_thread_period ();
    } while (ret == POK_ERRNO_EMPTY || ret == POK_ERRNO_TIMEOUT);
    ASSERT_RET(ret);""",
        path.read_text(),
        flags=re.MULTILINE,
    )
    if count != expected_count:
        sys.exit(f"Unexpected Ocarina queue receives: {path}")
    path.write_text(text)


example, directory = sys.argv[1:]
cpu = Path(directory)
if example == "simulink":
    guard_receives(cpu / "pr2/activity.c", 2)
else:
    for name in ("computer_partition", "printer_partition"):
        guard_receives(cpu / name / "activity.c", 1)
    computer = cpu / "computer_partition/subprograms.c"
    if example == "esterel":
        activity = cpu / "computer_partition/activity.c"
        replace(activity, '#include "subprograms.h"',
                '#include "subprograms.h"\n#include <test2_strl.h>')
        replace(computer, "<../../../esterel-code/test2_strl.h>", "<test2_strl.h>")
        replace(computer, "output = divider_res_esterel_tmpvar;",
                "*output = divider_res_esterel_tmpvar;")
    elif example == "lustre-academic":
        replace(computer, "output = inc_r_lustre_tmpvar;",
                "*output = inc_r_lustre_tmpvar;")

# The pinned backend omits the bound used by POK's port-name syscalls.
deployment = cpu / "kernel/deployment.c"
with deployment.open("a") as generated:
    names = re.search(r"pok_ports_names\[POK_CONFIG_NB_PORTS\] = \{([^}]+)\};",
                      deployment.read_text())
    if not names:
        sys.exit(f"Missing generated port names: {deployment}")
    bound = max(map(len, re.findall(r'"([^"]+)"', names[1])))
    generated.write(f"\nuint32_t pok_ports_names_max_len = {bound};\n")
