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

"""Wrap a Pico 2 flash binary in BOOTSEL-loadable UF2 blocks."""

import struct
import sys
from pathlib import Path

FLASH_BASE = 0x10000000
FLASH_SIZE = 4 * 1024 * 1024
PAYLOAD = 256
FAMILY_RP2350_ARM_S = 0xE48BFF59
FAMILY_RP2350_RISCV = 0xE48BFF5A


def main():
    source, output = map(Path, sys.argv[1:3])
    family = FAMILY_RP2350_RISCV if sys.argv[3:] == ["riscv"] else FAMILY_RP2350_ARM_S
    binary = source.read_bytes()
    if not 0 < len(binary) <= FLASH_SIZE:
        sys.exit("RP2350 image must fit in the Pico 2's 4 MiB flash")
    count = (len(binary) + PAYLOAD - 1) // PAYLOAD
    with output.open("wb") as stream:
        for index in range(count):
            offset = index * PAYLOAD
            stream.write(struct.pack(
                "<8I", 0x0A324655, 0x9E5D5157, 0x2000,
                FLASH_BASE + offset, PAYLOAD, index, count, family,
            ))
            stream.write(binary[offset:offset + PAYLOAD].ljust(476, b"\0"))
            stream.write(struct.pack("<I", 0x0AB16F30))


if __name__ == "__main__":
    main()
