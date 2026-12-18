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

"""Require a passing Meson result for every inventoried x86 baseline fixture."""

import json
import sys
from pathlib import Path


def main():
    root = Path(__file__).resolve().parents[1]
    matrix = json.loads((root / 'testsuite/arinc653/part1-5.json').read_text())
    results = {}
    for line in Path(sys.argv[1]).read_text().splitlines():
        test = json.loads(line)
        name = test['name'].removeprefix('POK:')
        results.setdefault(name, []).append(test['result'])

    for service, row in matrix['services'].items():
        candidates = ([row['apex']] if 'apex' in row else []) + row.get('native', [])
        for name in candidates:
            if name not in matrix['fixtures']:
                sys.exit(f'{service}: unknown fixture {name}')

    if not matrix['fixtures']:
        sys.exit('No required APEX baseline fixtures')
    failures = []
    for name, fixture in matrix['fixtures'].items():
        if not (root / fixture['expected']).is_file():
            failures.append(f'{name}: missing expected transcript')
        if results.get(name) != ['OK']:
            failures.append(f'{name}: expected one OK result, got {results.get(name, "no result")}')
    if failures:
        sys.exit('\n'.join(failures))


if __name__ == '__main__':
    main()
