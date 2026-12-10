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

"""Report dispatched instructions in the x86 hello-world kernel and partition."""

import argparse
import csv
from html import escape
from itertools import groupby
from pathlib import Path
import re
import subprocess
import tempfile


def image_text(image):
    sections = subprocess.check_output(['readelf', '-WS', image], text=True)
    section = re.search(r'\]\s+\.text\s+\S+\s+([0-9a-f]+)\s+\S+\s+([0-9a-f]+)', sections)
    if not section:
        raise ValueError(f'{image}: no .text section')
    start, size = (int(value, 16) for value in section.groups())
    listing = subprocess.check_output(['objdump', '-dwj', '.text', image], text=True)
    instructions = {
        int(value, 16)
        for value in re.findall(r'^\s*([0-9a-f]+):\s+[0-9a-f]{2}\s', listing, re.M)
    }
    return start, start + size - 1, instructions


def load_base(serial):
    output = serial.read_text()
    if 'POK kernel initialized' not in output or 'Hello, World!' not in output:
        raise ValueError('guest did not print the expected hello-world messages')
    loads = re.findall(r'^\[XCOV\] Partition (\d+) loaded at addr virt=\|([0-9a-f]+)\|, '
                       r'phys=\|([0-9a-f]+)\|$', output, re.M)
    if len(loads) != 1 or loads[0][:2] != ('0', '0') or int(loads[0][2], 16) == 0:
        raise ValueError('expected one relocated partition; use -Dc_args=-DPOK_NEEDS_COVERAGE_INFOS')
    return int(loads[0][2], 16)


def collect(kernel, partition):
    kstart, kend, kernel_insns = image_text(kernel)
    pstart, pend, part_insns = image_text(partition)
    with tempfile.TemporaryDirectory() as work:
        serial = Path(work) / 'boot.log'
        traced = Path(work) / 'traced.log'
        qemu = ['timeout', '90', 'qemu-system-i386',
                '-accel', 'tcg,thread=single,one-insn-per-tb=on',
                '-display', 'none', '-monitor', 'none', '-nic', 'none',
                '-no-reboot', '-kernel', str(kernel)]
        subprocess.run([*qemu, '-serial', f'file:{serial}'], check=True)
        base = load_base(serial)
        regions = {0: (kstart, kend), base: (pstart, pend)}
        observed = {segment: set() for segment in regions}
        ranges = f'{kstart:#x}..{kend:#x},{base + pstart:#x}..{base + pend:#x}'
        trace = re.compile(rb'^Trace \d+: \S+ \[([0-9a-f]+)/([0-9a-f]+)/')
        with subprocess.Popen([*qemu, '-serial', f'file:{traced}', '-d', 'exec,nochain',
                               '-dfilter', ranges, '-D', '/dev/stdout'],
                              stdout=subprocess.PIPE) as run:
            for line in run.stdout:
                entry = trace.match(line)
                if entry:
                    segment, pc = (int(value, 16) for value in entry.groups())
                    if segment in regions:
                        start, end = regions[segment]
                        if start <= pc - segment <= end:
                            observed[segment].add(pc - segment)
            if run.wait():
                raise ValueError(f'traced QEMU exited with status {run.returncode}')
        if load_base(traced) != base:
            raise ValueError('partition relocated between boots')

    for label, elf, segment, static in [('kernel', kernel, 0, kernel_insns),
                                        ('partition', partition, base, part_insns)]:
        hits = observed[segment]
        if not hits or not hits <= static:
            raise ValueError(f'{label}: trace is empty or contains PCs not decoded in .text')
        for pc in sorted(static):
            yield label, elf.name, f'{pc:#x}', f'{segment + pc:#x}', int(pc in hits)


def write_html(output, rows):
    output.write("""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>POK x86 hello-world instruction dispatch coverage</title>
<h1>POK x86 hello-world instruction dispatch coverage</h1>
<p>Stock QEMU TCG block entries for instructions decoded in .text.
Observed means dispatched, not necessarily retired.
This is not XCOV, source coverage, branch coverage, or timing data.</p>
""")
    for component, group in groupby(rows, key=lambda row: row[0]):
        instructions = list(group)
        elf = instructions[0][1]
        hits = sum(row[4] for row in instructions)
        output.write(f'<h2>{escape(component)}: {escape(elf)}</h2>\n')
        output.write(f'<p>{hits} / {len(instructions)} instructions observed.</p>\n')
        output.write('<table><thead><tr><th scope="col">ELF PC</th>'
                     '<th scope="col">Guest linear PC</th>'
                     '<th scope="col">Dispatch</th></tr></thead><tbody>\n')
        for _, _, pc, linear, observed in instructions:
            status = 'Observed' if observed else 'Not observed'
            output.write(f'<tr><td>{pc}</td><td>{linear}</td><td>{status}</td></tr>\n')
        output.write('</tbody></table>\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('builddir', type=Path)
    parser.add_argument('report', type=Path)
    parser.add_argument('--html', type=Path, help='also write a standalone HTML report')
    args = parser.parse_args()
    if args.html is not None and (args.html.resolve() == args.report.resolve()
                                  or (args.html.exists() and args.report.exists()
                                      and args.html.samefile(args.report))):
        parser.error('CSV and HTML output paths must be different')
    fixture = 'hello_world_shutdown_qemu'
    try:
        rows = list(collect(args.builddir / f'{fixture}-pok.elf',
                            args.builddir / f'{fixture}-pr1.elf'))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
    with args.report.open('w', newline='') as output:
        writer = csv.writer(output)
        writer.writerow(['component', 'elf', 'elf_pc', 'guest_linear_pc', 'observed'])
        writer.writerows(rows)
    if args.html is not None:
        with args.html.open('w', encoding='utf-8') as output:
            write_html(output, rows)


if __name__ == '__main__':
    main()
