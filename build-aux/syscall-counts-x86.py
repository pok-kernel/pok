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

"""Count ring-3 POK syscall entries in the x86 hello/shutdown fixture."""

import argparse
from collections import Counter
import csv
from pathlib import Path
import re
import subprocess
import tempfile


# libpok/arch/x86/syscall.c uses decimal interrupt 42 and passes the ID in EAX.
# Match the interrupt header (not successive register dumps or hardware IRQs).
SYSCALL = re.compile(
    rb'^\s*\d+:\s+v=2a e=[0-9a-f]+ i=1 cpl=3 .*'
    rb' env->regs\[R_EAX\]=([0-9a-f]+)\s*$'
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='Meson build with hello_world_shutdown_qemu')
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    image = args.build / 'hello_world_shutdown_qemu-pok.elf'
    if not image.is_file():
        parser.error(f'fixture image not found: {image}')
    counts = Counter()
    with tempfile.TemporaryDirectory() as work:
        serial = Path(work) / 'serial.log'
        interrupts = Path(work) / 'interrupts.log'
        command = [
            'qemu-system-i386', '-accel', 'tcg,thread=single', '-smp', '1',
            '-display', 'none', '-monitor', 'none', '-nic', 'none', '-no-reboot',
            '-serial', f'file:{serial}', '-kernel', str(image),
            '-d', 'int', '-D', str(interrupts),
        ]
        try:
            subprocess.run(command, timeout=30, check=True)
        except (OSError, subprocess.SubprocessError) as error:
            parser.error(f'QEMU run failed: {error}')
        if not serial.is_file() or not interrupts.is_file():
            parser.error('QEMU did not produce both serial and interrupt logs')
        output = serial.read_bytes()
        if b'POK kernel initialized' not in output or b'Hello, World!' not in output.splitlines():
            parser.error('fixture did not boot and print its expected payload')
        with interrupts.open('rb') as log:
            for line in log:
                match = SYSCALL.match(line)
                if match:
                    counts[int(match[1], 16)] += 1
        # Both entries must be visible for this fixture. In particular, a
        # reset that exits under -no-reboot is not sufficient.
        if not counts[10] or not counts[707]:
            parser.error('missing console-write or shutdown syscall in QEMU interrupt log')
    with args.report.open('w', newline='') as report:
        writer = csv.writer(report)
        writer.writerow(['syscall_id', 'entries'])
        writer.writerows(sorted(counts.items()))


if __name__ == '__main__':
    main()
