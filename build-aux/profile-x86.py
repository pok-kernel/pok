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

"""Count executed kernel translation-block entries by address."""

import argparse
from collections import Counter
import csv
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    sections = subprocess.check_output(['readelf', '-WS', args.image], text=True)
    section = re.search(r'\]\s+\.text\s+\S+\s+([0-9a-f]+)\s+\S+\s+([0-9a-f]+)',
                        sections)
    if not section:
        parser.error('kernel ELF has no .text section')
    start, size = (int(value, 16) for value in section.groups())
    entry = re.compile(rb'^Trace \d+: \S+ \[[0-9a-f]+/([0-9a-f]+)/')
    counts = Counter()
    with tempfile.TemporaryDirectory() as work:
        serial = Path(work) / 'serial.log'
        cmd = ['timeout', '30', 'qemu-system-i386', '-accel', 'tcg,thread=single',
               '-display', 'none', '-monitor', 'none', '-nic', 'none',
               '-serial', f'file:{serial}', '-kernel', str(args.image),
               '-d', 'exec,nochain', '-dfilter', f'{start:#x}..{start+size-1:#x}']
        with subprocess.Popen(cmd, stderr=subprocess.PIPE) as qemu:
            for line in qemu.stderr:
                match = entry.match(line)
                if match:
                    pc = int(match[1], 16)
                    if start <= pc < start + size:
                        counts[pc] += 1
            status = qemu.wait()
        if status or not counts or 'POK kernel initialized' not in serial.read_text():
            parser.error(f'kernel trace incomplete (QEMU exit status: {status})')
    with args.report.open('w', newline='') as report:
        writer = csv.writer(report)
        writer.writerow(['kernel_pc', 'tb_entries'])
        writer.writerows((hex(pc), count) for pc, count in sorted(counts.items()))


if __name__ == '__main__':
    main()
