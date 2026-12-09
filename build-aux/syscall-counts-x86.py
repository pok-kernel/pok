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

"""Count x86 hello/shutdown syscall entries and optionally hardware interrupts."""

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


# QEMU emits this standalone line when servicing a hardware interrupt.
# Do not count the subsequent v= register dump as a second event.
HARDWARE_INTERRUPT = re.compile(rb'^Servicing hardware INT=0x([0-9a-f]{2})\s*$')
POK_TIMER_VECTOR = 0x20


def write_report(path, headings, counts):
    with path.open('w', newline='') as report:
        writer = csv.writer(report)
        writer.writerow(headings)
        writer.writerows(sorted(counts.items()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='Meson build with hello_world_shutdown_qemu')
    parser.add_argument('report', type=Path)
    parser.add_argument('--hardware-report', type=Path,
                        help='also write hardware-interrupt deliveries by vector')
    args = parser.parse_args()
    if args.hardware_report and args.hardware_report.resolve() == args.report.resolve():
        parser.error('syscall and hardware-interrupt reports must be different files')
    image = args.build / 'hello_world_shutdown_qemu-pok.elf'
    if not image.is_file():
        parser.error(f'fixture image not found: {image}')
    counts = Counter()
    hardware_counts = Counter()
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
                elif args.hardware_report:
                    match = HARDWARE_INTERRUPT.match(line)
                    if match:
                        hardware_counts[int(match[1], 16)] += 1
        # Both entries must be visible for this fixture. In particular, a
        # reset that exits under -no-reboot is not sufficient.
        if not counts[10] or not counts[707]:
            parser.error('missing console-write or shutdown syscall in QEMU interrupt log')
        if args.hardware_report and not hardware_counts[POK_TIMER_VECTOR]:
            parser.error('missing POK timer delivery (vector 0x20) in QEMU interrupt log')
    write_report(args.report, ['syscall_id', 'entries'], counts)
    if args.hardware_report:
        write_report(args.hardware_report, ['interrupt_vector', 'deliveries'], hardware_counts)


if __name__ == '__main__':
    main()
