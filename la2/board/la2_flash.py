#!/usr/bin/env python3
# This file is part of the Black Magic Debug project.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The bootloader protocol was taken from WeAct Studio's upgrade tool (mainly src/iapworker.cpp and src/iapctl.cpp in
# https://github.com/WeActStudio/CH32H417_LogicAnalyzer_Upgrade), which is also GPL-3.0-or-later:
# Copyright (C) 2026 WeAct Studio
"""
Build Black Magic Debug for an application slot of a WeAct Studio Logic Analyzer V2, and write it there using the
bootloader the board ships with. When given an image, write that one instead of building anything.

This goes to slot 1 unless --slot says otherwise. As shipped, slot 0 holds WeAct's logic analyzer, and slot 1 its USB to
UART and CMSIS-DAP application. Writing to a slot replaces what is in there. WeAct's images to restore these two are in
the Firmware folder of https://github.com/WeActStudio/WeActStudio.LogicAnalyzerV2.

An image only runs from the slot it was linked for. The other two slots and the bootloader are left alone, and the
bootloader starts the slot which was written last. Needs Linux and pyusb, as well as pyserial if the board is running
something which shows up as a serial port. Building needs ninja and the RISC-V GCC in the PATH, and meson too if the
build directory isn't set up yet. Only one board may be connected.
"""

import argparse
import errno
import re
import subprocess
import sys
import time
from pathlib import Path

import usb.core
import usb.util

# Other products use the same USB IDs, such as the FNIRSI DLA-16 and devices made from the chip vendor's bootloader
# example. So a board is only taken for one if its names are right too: USB ID, manufacturer, and product.
BOOTLOADER = (0x1a86, 0xfe17, 'WeAct Studio', 'Logic Analyzer V2')
LOGIC_ANALYZERS = (
    (0x1a86, 0x5537, 'WeAct Studio', 'Logic Analyzer V2'),
    (0x1a86, 0x5537, 'bitoscope', 'LA2 own firmware'),
)
# The vendor's USB to UART and CMSIS-DAP application, and the example for writing own applications
SERIAL_PORTS = (
    (0x1a86, 0x5540, 'WeAct Studio', 'USB UART DAP'),
    (0x1a86, 0x5541, 'WeAct Studio', 'USB UART DAP'),
    (0x1a86, 0x5542, 'WeAct Studio', 'CH32H417 Example'),
)
BLACK_MAGIC = (0x1d50, 0x6018, 'Black Magic Debug')
BLACK_MAGIC_PRODUCT = '(WeAct LA2)'
BLACK_MAGIC_UART_INTERFACE = 2
# Black Magic Debug and the stock USB to UART application go to the bootloader when their UART is set to this baud rate
MAGIC_BAUD = 2048

USB_DEVICES = Path('/sys/bus/usb/devices')

SLOT_ADDRESSES = (0x08006000, 0x08052000, 0x0809e000)
DEFAULT_SLOT = 1
SLOT_SIZE = 0x4c000
PAGE_SIZE = 8192

CMD_PROGRAM = 0x80
CMD_ERASE = 0x81
CMD_VERIFY = 0x82
CMD_END = 0x83
PROGRAM_CHUNK = 62
VERIFY_CHUNK = 56

SOURCE_DIR = Path(__file__).resolve().parents[2]
CROSS_FILE = SOURCE_DIR / 'cross-file' / 'weact-la2.ini'


class FlashError(Exception):
    pass


def run(*command):
    print('+', *command, flush=True)
    try:
        subprocess.run(command, check=True)
    except FileNotFoundError:
        raise FlashError(f'{command[0]} is needed for building, but is not in the PATH')
    except subprocess.CalledProcessError as error:
        raise FlashError(f'{command[0]} failed with exit code {error.returncode}, nothing was written to the board')


def build_image(build_dir, slot):
    """Build Black Magic Debug for the given slot, and return the path of the image."""
    # Other projects for this board have a copy of this script to write their own images
    if not CROSS_FILE.exists():
        raise FlashError('This is not in the source tree of Black Magic Debug for this board, so there is nothing to '
                         'build. Give the image to write.')
    if not (build_dir / 'build.ninja').exists():
        run('meson', 'setup', str(build_dir), str(SOURCE_DIR), '--cross-file', str(CROSS_FILE))
    name = f'blackmagic_weact_la2_slot{slot}.bin'
    run('ninja', '-C', str(build_dir), name)
    return build_dir / name


def check_slot_in_name(path, slot):
    """Refuse an image which is for another slot according to its file name, as it would not run."""
    for name_slot in re.findall(r'slot(\d)', path.name, re.IGNORECASE):
        if int(name_slot) != slot:
            raise FlashError(f'{path.name} is for slot {name_slot} according to its name, but slot {slot} was chosen. '
                             'An image only runs from the slot it was linked for, '
                             f'pass --slot {name_slot} to write this one.')


class Board:
    """A connected board, going by what the kernel already knows about it. This doesn't access the device."""

    def __init__(self, path):
        self.path = path
        self.identity = (int(self.attribute('idVendor') or '0', 16), int(self.attribute('idProduct') or '0', 16),
                         self.attribute('manufacturer'), self.attribute('product'))
        self.is_bootloader = self.identity == BOOTLOADER
        self.is_logic_analyzer = self.identity in LOGIC_ANALYZERS
        self.is_black_magic = self.identity[:3] == BLACK_MAGIC and BLACK_MAGIC_PRODUCT in self.identity[3]
        self.is_known = (self.is_bootloader or self.is_logic_analyzer or self.is_black_magic or
                         self.identity in SERIAL_PORTS)
        # The USB 2.0 and the USB 3 side of the same port are different ones to the kernel, but know about each other
        port = (path / 'port').resolve()
        self.ports = {port, (port / 'peer').resolve()}

    def attribute(self, name):
        try:
            return (self.path / name).read_text().strip()
        except OSError:
            return ''

    def usb_device(self):
        return usb.core.find(bus=int(self.attribute('busnum') or 0), address=int(self.attribute('devnum') or 0))

    def tty(self):
        """Get the serial port to select the magic baud rate on."""
        for entry in sorted(self.path.glob('*:*/tty/ttyACM*')):
            number = int((entry.parent.parent / 'bInterfaceNumber').read_text(), 16)
            if not self.is_black_magic or number == BLACK_MAGIC_UART_INTERFACE:
                return Path('/dev') / entry.name
        raise FlashError(f'The board at USB {self.path.name} has no serial port')


def find_boards():
    boards = []
    for path in sorted(USB_DEVICES.iterdir()):
        try:
            board = Board(path)
        except OSError:
            # This one was just unplugged, or restarted
            continue
        if board.is_known:
            boards.append(board)
    return boards


def find_board():
    boards = find_boards()
    if not boards:
        raise FlashError('No board found. Hold its KEY button while plugging it in to start the bootloader by hand.')
    if len(boards) > 1:
        raise FlashError(f'More than one board found, at USB {", ".join(board.path.name for board in boards)}. '
                         'Unplug all but the one to use.')
    return boards[0]


def request_bootloader(board):
    """Get whatever is running on the board to restart to the bootloader."""
    if board.is_logic_analyzer:
        print('Asking the logic analyzer firmware to start the bootloader')
        device = board.usb_device()
        if device is None:
            raise FlashError(f'The board at USB {board.path.name} is gone')
        usb.util.claim_interface(device, 0)
        device.write(0x01, b'\xae\x00', 1000)
        usb.util.dispose_resources(device)
        return

    tty = board.tty()
    print(f'Asking the firmware on {tty} to start the bootloader')
    import serial
    try:
        serial.Serial(str(tty), MAGIC_BAUD).close()
    except serial.SerialException as error:
        # It is fine for the board to be gone before this is through, but not to have no access to it
        if error.errno in (errno.EACCES, errno.EBUSY):
            raise FlashError(f'Cannot access {tty}: {error}')


class Bootloader:
    """
    This is a HID device, for which not every kernel provides a hidraw node. All it does is to exchange 64 byte
    reports over a pair of interrupt endpoints though, so do that ourselves.
    """
    EP_OUT = 0x02
    EP_IN = 0x82

    def __init__(self, device):
        self.device = device
        if device.is_kernel_driver_active(0):
            device.detach_kernel_driver(0)
        usb.util.claim_interface(device, 0)
        # Get rid of any stale replies
        while self.read(0.05) is not None:
            pass

    def close(self):
        usb.util.dispose_resources(self.device)

    def write(self, data):
        self.device.write(self.EP_OUT, bytes(data).ljust(64, b'\0'), 1000)

    def read(self, timeout):
        try:
            return bytes(self.device.read(self.EP_IN, 64, int(timeout * 1000)))
        except usb.core.USBTimeoutError:
            return None

    def command(self, data, what, timeout=2.0):
        self.write(data)
        reply = self.read(timeout)
        if reply is None:
            raise FlashError(f'Timeout while {what}')
        if reply[:2] != b'\0\0':
            raise FlashError(f'Error while {what}, the reply was {reply[:8].hex(" ")}')

    def erase(self, address):
        self.command(bytes([CMD_ERASE, 0]) + address.to_bytes(4, 'little'), 'erasing', 15.0)

    def program(self, image):
        # There is no address here, it all goes after each other starting from what was given to the erase command
        for offset in range(0, len(image), PROGRAM_CHUNK):
            chunk = image[offset:offset + PROGRAM_CHUNK]
            self.command(bytes([CMD_PROGRAM, len(chunk)]) + chunk, f'programming at offset {offset:#x}')
        self.write([CMD_PROGRAM, 0])
        self.read(0.5)

    def verify(self, address, image):
        for offset in range(0, len(image), VERIFY_CHUNK):
            chunk = image[offset:offset + VERIFY_CHUNK]
            self.command(bytes([CMD_VERIFY, len(chunk)]) + (address + offset).to_bytes(4, 'little') + chunk,
                         f'verifying at {address + offset:#010x}')

    def end(self):
        self.write([CMD_END, 0])


def wait_for_bootloader(ports, timeout):
    """Wait for the bootloader to show up on one of the given ports, which are those of the board."""
    deadline = time.monotonic() + timeout
    while True:
        devices = [board.usb_device() for board in find_boards() if board.is_bootloader and board.ports & ports]
        if devices and devices[0] is not None:
            device = devices[0]
            try:
                return Bootloader(device)
            except usb.core.USBError as error:
                # udev takes a moment to set up the access rights of a device that just appeared
                if time.monotonic() > deadline:
                    raise FlashError(f'Cannot access the bootloader, is there an udev rule for 1a86:fe17? {error}')
        elif time.monotonic() > deadline:
            raise FlashError('The bootloader did not show up')
        time.sleep(0.1)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('image', nargs='?', type=Path, help='write this image, instead of building Black Magic Debug')
    parser.add_argument('--slot', type=int, choices=range(len(SLOT_ADDRESSES)), default=DEFAULT_SLOT,
                        help='the application slot to build for and write to, a given image has to be linked for it '
                             '(default: %(default)s)')
    parser.add_argument('--build-dir', type=Path, default=SOURCE_DIR / 'build',
                        help='where to build, gets set up if needed (default: %(default)s)')
    parser.add_argument('--bootloader', action='store_true', help='only start the bootloader')
    args = parser.parse_args()
    if args.image is not None and args.bootloader:
        parser.error('give either an image, or --bootloader')

    slot_address = SLOT_ADDRESSES[args.slot]

    try:
        image = b''
        if not args.bootloader:
            if args.image is None:
                path = build_image(args.build_dir, args.slot)
            else:
                path = args.image
                check_slot_in_name(path, args.slot)
            image = path.read_bytes()
            # The bootloader writes whole pages only
            image = image.ljust((len(image) + PAGE_SIZE - 1) // PAGE_SIZE * PAGE_SIZE, b'\xff')
            if not image or len(image) > SLOT_SIZE:
                raise FlashError(f'The image is {len(image)} bytes, it has to be 1 to {SLOT_SIZE} bytes')

        board = find_board()
        if not board.is_bootloader:
            request_bootloader(board)
        bootloader = wait_for_bootloader(board.ports, 10.0)
        print('Bootloader found')
        try:
            if args.bootloader:
                return 0
            print(f'Erasing slot {args.slot} at {slot_address:#010x}')
            bootloader.erase(slot_address)
            print(f'Programming {len(image)} bytes')
            bootloader.program(image)
            print('Verifying')
            bootloader.verify(slot_address, image)
            print('Done, starting the new firmware')
            bootloader.end()
        finally:
            bootloader.close()
    except (FlashError, OSError) as error:
        print(f'Error: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
