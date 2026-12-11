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

#!/usr/bin/env python3
"""Lower explicit FIFO policies from Ocarina's normalized AADL to pok_c."""
import re
import sys
from pathlib import Path


def lower(model, header, processor):
    # The pinned ARINC653 backend always emits RR. Work from normalized AADL
    # (validated by Ocarina), and use slots to cross-check partition indices.
    match = re.search(
        rf"^\s*processor implementation {re.escape(processor)}\s*$"
        rf"(.*?)^\s*end {re.escape(processor)};",
        model, re.I | re.M | re.S,
    )
    if not match:
        raise ValueError(f"missing processor implementation {processor}")
    implementation = match[1]
    partitions = {}
    for name, properties in re.findall(
        r"^\s*(\w+)\s*:\s*virtual processor\s+[\w.:]+\s*(?:\{([^{}]*)\})?\s*;",
        implementation, re.I | re.M,
    ):
        policy = re.search(r"POK_FIFO::Policy\s*=>\s*(\w+)\s*;", properties, re.I)
        partitions[name.lower()] = {
            "preemptive": "POK_SCHED_FIFO",
            "nonpreemptive": "POK_SCHED_FIFO_NONPREEMPTIVE",
        }[policy[1].lower()] if policy else "POK_SCHED_RR"
    if not partitions or implementation.lower().count("pok_fifo::policy") != sum(
        p != "POK_SCHED_RR" for p in partitions.values()
    ):
        raise ValueError("FIFO policies must be attached to virtual processor subcomponents")
    if all(p == "POK_SCHED_RR" for p in partitions.values()):
        raise ValueError("no explicit FIFO policies")

    slots = re.search(r"POK::Slots_Allocation\s*=>\s*([^;]+);", implementation, re.I)
    generated = re.search(r"^#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION \{([\d, ]+)\}$",
                          header, re.M)
    schedulers = re.search(r"^#define POK_CONFIG_PARTITIONS_SCHEDULER \{([^{}]+)\}$",
                           header, re.M)
    if not slots or not generated or not schedulers:
        raise ValueError("missing slot or scheduler table")
    names = re.findall(r"reference\s*\(\s*(\w+)\s*\)", slots[1], re.I)
    indices = [int(i) for i in generated[1].split(",")]
    count = len(partitions)
    if (len(names) != len(indices) or set(map(str.lower, names)) != partitions.keys()
            or set(indices) != set(range(count))
            or [s.strip() for s in schedulers[1].split(",")] != ["POK_SCHED_RR"] * count):
        raise ValueError("unexpected ARINC653 scheduler or slot mapping")
    partition_indices = {}
    for name, i in zip(names, indices):
        name = name.lower()
        if partition_indices.setdefault(name, i) != i:
            raise ValueError(f"inconsistent slots for {name}")
    if len(set(partition_indices.values())) != count:
        raise ValueError("duplicate partition index")

    policies = [""] * count
    for name, i in partition_indices.items():
        policies[i] = partitions[name]
    if "POK_SCHED_RR" not in policies:
        header = re.sub(r"^#define POK_NEEDS_SCHED_RR 1\n", "", header, flags=re.M)
        schedulers = re.search(r"^#define POK_CONFIG_PARTITIONS_SCHEDULER \{([^{}]+)\}$",
                               header, re.M)
    needs = "".join(f"#define {p.replace('POK_SCHED_', 'POK_NEEDS_SCHED_')} 1\n"
                    for p in sorted(set(policies) - {"POK_SCHED_RR"}))
    return (header[:schedulers.start()] + needs
            + "#define POK_CONFIG_PARTITIONS_SCHEDULER {" + ",".join(policies) + "}"
            + header[schedulers.end():])


if __name__ == "__main__":
    model, path = map(Path, sys.argv[1:3])
    path.write_text(lower(model.read_text(), path.read_text(), sys.argv[3]))
