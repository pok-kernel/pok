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

"""Check the decimal schedule macros produced by Ocarina 2021.1."""
import argparse
import re
from pathlib import Path


def check_schedule(text, required_partitions=()):
    def macro(name, pattern):
        matches = list(re.finditer(
            rf"^#define[ \t]+POK_CONFIG_{name}[ \t]+([^\n]+)$",
            text, re.MULTILINE,
        ))
        if len(matches) != 1 or not re.fullmatch(pattern, matches[0][1].strip()):
            raise ValueError(f"expected one decimal POK_CONFIG_{name} definition")
        return [int(n) for n in re.findall(r"[0-9]+", matches[0][1])]

    number = r"(?:0|[1-9][0-9]*)"
    numbers = rf"\{{[ \t]*{number}(?:[ \t]*,[ \t]*{number})*[ \t]*\}}"
    slots = macro("SCHEDULING_SLOTS", numbers)
    allocation = macro("SCHEDULING_SLOTS_ALLOCATION", numbers)
    (count,) = macro("SCHEDULING_NBSLOTS", number)
    (frame,) = macro("SCHEDULING_MAJOR_FRAME", number)
    (partitions,) = macro("NB_PARTITIONS", number)

    if not 1 <= count <= 255 or count != len(slots) or count != len(allocation):
        raise ValueError(
            f"slot count {count}, durations {len(slots)}, allocations {len(allocation)}"
        )
    if any(slot == 0 for slot in slots):
        raise ValueError("slot durations must be positive")
    if sum(slots) != frame:
        raise ValueError(f"slot durations total {sum(slots)} but major frame is {frame}")
    if any(partition >= partitions or partition > 255 for partition in allocation):
        raise ValueError(f"allocation {allocation} contains an invalid partition ID")
    missing = sorted(set(required_partitions) - set(allocation))
    if missing:
        raise ValueError(f"required partition IDs lack a slot: {missing}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("deployment", type=Path)
    parser.add_argument("--require-partition", type=int, action="append", default=[],
                        help="require this partition ID to be scheduled (repeatable)")
    args = parser.parse_args()
    try:
        check_schedule(args.deployment.read_text(), args.require_partition)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{args.deployment}: {error}\n")


if __name__ == "__main__":
    main()
