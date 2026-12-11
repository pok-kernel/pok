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
#                                      Copyright (c) 2007-2026 POK team

"""Lower the protected Ravenscar data in SIGAda09 for pinned pok_c.

This is deliberately model-specific, not a C parser or a general AADL
backend. Fail on unfamiliar model or generated code rather than silently
leaving a shared-data access unprotected.
"""

import re
import sys
from pathlib import Path


def require(condition, description):
    if not condition:
        raise SystemExit(f"Unexpected SIGAda09 {description}")


def replace_once(text, old, new):
    require(text.count(old) == 1, old)
    return text.replace(old, new)


def lower(model, node):
    model = re.sub(r"--[^\n]*", "", model).lower()
    partition = re.findall(
        r"process implementation partition\.ravenscar\s+(.*?)"
        r"end partition\.ravenscar;", model, re.S)
    require(len(partition) == 1, "Ravenscar implementation")
    require(re.findall(r"(\w+)\s*:\s*data\b", partition[0]) == ["instancied_black"],
            "shared data instances")
    require(re.findall(r"concurrency_control_protocol\s*=>\s*(\w+)", partition[0])
            == ["immediate_priority_ceiling_protocol"], "concurrency policy")
    users = set(re.findall(r"data access instancied_black\s*->\s*(\w+)\.", partition[0]))
    require(users == {"instancied_j2", "instancied_j5"}, "data access connections")
    require(re.search(r"part2\s*:\s*process partition\.ravenscar;", model),
            "Ravenscar partition name")

    activity = node / "part2/activity.c"
    main = node / "part2/main.c"
    deployment = node / "part2/deployment.h"
    kernel = node / "kernel/deployment.h"
    code = activity.read_text()
    init = main.read_text()
    config = kernel.read_text()
    priorities = dict(re.findall(
        r"tattr\.ENTRY_POINT = (\w+)_job;\s*tattr\.BASE_PRIORITY = (\d+);", init))
    require(users <= priorities.keys(), "generated priorities")
    ceiling = max(int(priorities[user]) for user in users)
    require(0 <= ceiling <= 255, "ceiling range")

    protected = set()
    jobs = r"(void\* (\w+)_job \(void\)\n\{.*?\n\})"

    def wrap(match):
        body, job = match.groups()
        if job not in users:
            return body
        call = re.findall(r"^    \w+ \(&\(instancied_black\)\);$", body, re.M)
        require(len(call) == 1 and body.count("instancied_black") == 1,
                f"shared-data call in {job}")
        protected.add(job)
        return body.replace(call[0], (
            "    if (pok_mutex_lock(sigada09_black_mutex) != POK_ERRNO_OK)\n"
            "      __builtin_trap();\n"
            f"{call[0]}\n"
            "    if (pok_mutex_unlock(sigada09_black_mutex) != POK_ERRNO_OK)\n"
            "      __builtin_trap();"
            "\n#ifdef POK_SIGADA09_CEILING_SMOKE_TEST\n"
            f"    sigada09_check_restored({priorities[job]}, {ceiling});\n"
            "#endif"
        ))

    code = re.sub(jobs, wrap, code, flags=re.S)
    # The sole other occurrence is the generated extern declaration.
    require(protected == users and code.count("instancied_black") == 1 + len(users),
            "unaccounted shared-data references")
    support = "#include <core/mutex.h>\n"
    code = support + """extern pok_mutex_id_t sigada09_black_mutex;
#ifdef POK_SIGADA09_CEILING_SMOKE_TEST
void sigada09_check_restored(unsigned int base, unsigned int ceiling);
#endif
""" + code
    init = replace_once(init, "  SET_PARTITION_MODE (NORMAL, &(ret));", (
        f"  if (pok_mutex_create_ceiling(&sigada09_black_mutex, {ceiling}) != POK_ERRNO_OK)\n"
        "    __builtin_trap();\n"
        "  SET_PARTITION_MODE (NORMAL, &(ret));"
    ))
    init = support + "pok_mutex_id_t sigada09_black_mutex;\n" + init
    # Match the generated partition order before changing the lock budget.
    require("#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION {0,1,2}" in config,
            "partition order")
    for old, new in [
        # The loader checks packed ELF size, including debug sections.
        ("POK_CONFIG_PARTITIONS_SIZE {80000,80000,80000}",
         "POK_CONFIG_PARTITIONS_SIZE {131072,131072,131072}"),
        ("POK_CONFIG_NB_LOCKOBJECTS 1", "POK_CONFIG_NB_LOCKOBJECTS 2"),
        ("POK_CONFIG_PARTITIONS_NLOCKOBJECTS {0,0,1}", "POK_CONFIG_PARTITIONS_NLOCKOBJECTS {0,1,1}"),
        ("POK_NEEDS_SCHED_RR 1", "POK_NEEDS_SCHED_RR 1\n#define POK_NEEDS_SCHED_STATIC 1"
         "\n#define POK_NEEDS_THREAD_ID 1\n#define POK_NEEDS_THREAD_SLEEP 1"),
        ("POK_CONFIG_PARTITIONS_SCHEDULER {POK_SCHED_RR,POK_SCHED_RR,POK_SCHED_RR}",
         "POK_CONFIG_PARTITIONS_SCHEDULER {POK_SCHED_RR,POK_SCHED_STATIC,POK_SCHED_RR}"),
    ]:
        config = replace_once(config, f"#define {old}\n", f"#define {new}\n")
    header = replace_once(deployment.read_text(), "\n#endif",
                          "\n#define POK_NEEDS_MUTEXES 1\n\n#endif")
    for path, contents in ((activity, code), (main, init), (kernel, config), (deployment, header)):
        path.write_text(contents)

    # ARINC653 output omits process names and emits timing fields in ms.
    for name in ("part1", "part2", "part3"):
        path = node / name / "main.c"
        text = path.read_text()
        text = replace_once(text, "PROCESS_ATTRIBUTE_TYPE tattr;",
                            "PROCESS_ATTRIBUTE_TYPE tattr = {0};")
        text = re.sub(r"(  tattr.ENTRY_POINT = (\w+)_job;)",
                      r'  strcpy(tattr.NAME, "\2");\n\1', text)
        text = re.sub(r"(tattr\.(?:PERIOD|DEADLINE|TIME_CAPACITY) = )(\d+);",
                      lambda m: f"{m[1]}{int(m[2]) * 1_000_000}ULL;", text)
        path.write_text("#include <libc/string.h>\n" + text)


if __name__ == "__main__":
    lower(Path(sys.argv[1]).read_text(), Path(sys.argv[2]))
