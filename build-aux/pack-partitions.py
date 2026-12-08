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

"""Produce the legacy partition archive and its padded size table."""

import sys
from pathlib import Path


def main():
    source, archive, *partitions = map(Path, sys.argv[1:])
    sizes = []
    with archive.open('wb') as output:
        for partition in partitions:
            data = partition.read_bytes()
            # Match the legacy packer: append four bytes if already aligned.
            padding = 4 - len(data) % 4
            output.write(data)
            output.write(bytes(padding))
            sizes.append(str(len(data) + padding))
    source.write_text(
        '#include <types.h>\nuint32_t part_sizes[] = {' + ', '.join(sizes) + '};\n',
        encoding='ascii',
    )


if __name__ == '__main__':
    main()
