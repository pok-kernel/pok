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

"""Boot an x86 POK image and compare the partition's serial output."""

import difflib
import re
import subprocess
import sys
from pathlib import Path


def main():
    qemu, image, expected_path, *options = sys.argv[1:]
    # Give generated single-core deployments a virtual clock independent of
    # runner load, so host scheduling does not decide when guest PIT IRQs fire.
    timing = ['-icount', 'shift=3'] if '--icount' in options else []
    options = [option for option in options if option != '--icount']
    smp = bool(options and options[0].startswith('--smp-'))
    # The legacy Intel MP table exposes sockets, not all cores in a socket.
    topology = ['-smp', '4,sockets=4,cores=1,threads=1'] if smp else []
    accelerator = 'tcg,thread=single' if smp else 'tcg'
    try:
        result = subprocess.run(
            [qemu, '-accel', accelerator, '-display', 'none', '-monitor', 'none',
             '-serial', 'stdio', '-nic', 'none', *timing, *topology, '-kernel', image],
            stdout=subprocess.PIPE, text=True, errors='replace', timeout=45,
        )
    except subprocess.TimeoutExpired as exc:
        print((exc.stdout or b'').decode(errors='replace'), file=sys.stderr)
        sys.exit('QEMU timed out before shutdown')
    _, marker, actual = result.stdout.partition('POK kernel initialized\n')
    if result.returncode or not marker:
        print(result.stdout, file=sys.stderr)
        sys.exit('POK did not boot and shut down successfully')
    expected = Path(expected_path).read_text()
    if smp:
        if 'Assertion `' in result.stdout or 'FATAL ERROR' in result.stdout:
            sys.exit(result.stdout)
        if options != ['--smp-events']:
            actual = 'SUCCESS!!!\n' * actual.count('SUCCESS!!!')
        else:
            mask = re.findall(r'\[cpu\] P1 mask=(\d+)$', result.stdout, re.MULTILINE)
            waiter = re.findall(r'\[cpu\] P2 waiter=(\d+)$', result.stdout, re.MULTILINE)
            if len(mask) != 1 or len(waiter) != 1 or int(waiter[0]) > 3:
                sys.exit(actual)
            cpu_mask = int(mask[0])
            last_cpu = 1 << int(waiter[0])
            if cpu_mask & last_cpu or cpu_mask | last_cpu != 0b1111:
                sys.exit(f'Unexpected APIC IDs: partition 1 mask={cpu_mask}, partition 2 waiter={waiter[0]}')
            actual = '[cpu] event work verified on all four vCPUs\n'
    elif options:
        actual = ''.join(line for line in actual.splitlines(keepends=True)
                         if line.startswith(options[0]))
    if actual.rstrip('\n') != expected.rstrip('\n'):
        sys.stderr.writelines(difflib.unified_diff(
            expected.splitlines(keepends=True), actual.splitlines(keepends=True),
            fromfile=expected_path, tofile='QEMU serial output',
        ))
        sys.exit(1)
    print(actual, end='')


if __name__ == '__main__':
    main()
