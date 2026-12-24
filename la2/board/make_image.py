#!/usr/bin/env python3
# This file is part of the Black Magic Debug project.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Combine the binaries for the two cores of the CH32H417 to the image that goes into an application slot."""

import subprocess
import sys
import tempfile
from pathlib import Path

SLOT_SIZE = 0x4c000


def to_binary(objcopy: str, elf: str) -> bytes:
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / 'image.bin'
        subprocess.run([objcopy, '-O', 'binary', elf, str(binary)], check=True)
        return binary.read_bytes()


def main() -> int:
    if len(sys.argv) != 6:
        print(f'usage: {sys.argv[0]} objcopy v3f.elf v3f_size v5f.elf output.bin', file=sys.stderr)
        return 2
    objcopy, v3f_elf, v3f_size, v5f_elf, output = sys.argv[1:]
    stub_size = int(v3f_size, 0)
    stub = to_binary(objcopy, v3f_elf)
    firmware = to_binary(objcopy, v5f_elf)
    if len(stub) > stub_size:
        print(f'The V3F boot stub is too large: {len(stub)} > {stub_size} bytes', file=sys.stderr)
        return 1
    image = stub.ljust(stub_size, b'\xff') + firmware
    if len(image) > SLOT_SIZE:
        print(f'The image is too large: {len(image)} > {SLOT_SIZE} bytes', file=sys.stderr)
        return 1
    Path(output).write_bytes(image)
    print(f'Image for the application slot: {len(image)} of {SLOT_SIZE} bytes')
    return 0


if __name__ == '__main__':
    sys.exit(main())
