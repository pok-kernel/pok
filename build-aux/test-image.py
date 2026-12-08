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
import subprocess
import sys
from pathlib import Path


def main():
    qemu, image, expected_path, *options = sys.argv[1:]
    result = subprocess.run(
        [qemu, '-accel', 'tcg', '-display', 'none', '-monitor', 'none',
         '-serial', 'stdio', '-nic', 'none', '-kernel', image],
        stdout=subprocess.PIPE, text=True, errors='replace', timeout=45,
    )
    _, marker, actual = result.stdout.partition('POK kernel initialized\n')
    if result.returncode or not marker:
        print(result.stdout, file=sys.stderr)
        sys.exit('POK did not boot and shut down successfully')
    expected = Path(expected_path).read_text()
    if options == ['--receiver-only']:
        actual = ''.join(line for line in actual.splitlines(keepends=True)
                         if line.startswith('Receive value '))
    if actual.rstrip('\n') != expected.rstrip('\n'):
        sys.stderr.writelines(difflib.unified_diff(
            expected.splitlines(keepends=True), actual.splitlines(keepends=True),
            fromfile=expected_path, tofile='QEMU serial output',
        ))
        sys.exit(1)
    print(actual, end='')


if __name__ == '__main__':
    main()
