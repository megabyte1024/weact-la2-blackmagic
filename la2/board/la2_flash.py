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
bootloader starts the slot which was written last. Only one board may be connected.

Needs Linux or Windows, and pyusb, as well as pyserial if the board is running something which shows up as a serial
port. On Windows, pyusb needs the Python package libusb-package, or libusb-1.0.dll in the PATH. Logic analyzer firmware
can have the WinUSB driver or the one of the chip vendor there. Building needs ninja and the RISC-V GCC in the PATH, and
meson too if the build directory isn't set up yet.
"""

import argparse
import ctypes
import errno
import re
import struct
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

    def send(self, endpoint, data):
        """Send something to the firmware on the board."""
        device = self.usb_device()
        if device is None:
            raise FlashError(f'The board at USB {self.path.name} is gone')
        usb.util.claim_interface(device, 0)
        device.write(endpoint, data, 1000)
        usb.util.dispose_resources(device)

    def usb_device(self):
        return usb.core.find(bus=int(self.attribute('busnum') or 0), address=int(self.attribute('devnum') or 0))

    def tty(self):
        """Get the serial port to select the magic baud rate on."""
        for entry in sorted(self.path.glob('*:*/tty/ttyACM*')):
            number = int((entry.parent.parent / 'bInterfaceNumber').read_text(), 16)
            if not self.is_black_magic or number == BLACK_MAGIC_UART_INTERFACE:
                return Path('/dev') / entry.name
        raise FlashError(f'The board at USB {self.path.name} has no serial port')


def libusb():
    """Get the libusb for pyusb: the one it finds by itself, or else the one from the package libusb-package."""
    import usb.backend.libusb1
    backend = usb.backend.libusb1.get_backend()
    if backend is None:
        try:
            import libusb_package
        except ImportError:
            raise FlashError('libusb was not found. Install the Python package libusb-package, or add the folder of '
                             'libusb-1.0.dll to the PATH.')
        backend = libusb_package.get_libusb1_backend()
    return backend


class WindowsBoard(Board):
    """The same going by what Windows knows about it. That doesn't include the manufacturer."""

    def __init__(self, instance_id, product, service):
        self.path = Path(instance_id)
        self.has_wch_driver = service.lower() in ('ch375', 'ch375_a64', 'ch375_m64')
        self.serial_number = instance_id.rpartition('\\')[2]
        ids = re.match(r'USB\\VID_([0-9A-F]{4})&PID_([0-9A-F]{4})\\', instance_id, re.IGNORECASE)
        self.identity = (int(ids[1], 16), int(ids[2], 16), product) if ids else (0, 0, '')

        def without_manufacturer(identity):
            return identity[:2] + identity[3:]

        self.is_bootloader = self.identity == without_manufacturer(BOOTLOADER)
        self.is_logic_analyzer = self.identity in map(without_manufacturer, LOGIC_ANALYZERS)
        self.is_black_magic = self.identity[:2] == BLACK_MAGIC[:2] and BLACK_MAGIC_PRODUCT in product
        self.is_known = (self.is_bootloader or self.is_logic_analyzer or self.is_black_magic or
                         self.identity in map(without_manufacturer, SERIAL_PORTS))
        # Windows doesn't tell which USB 2.0 and USB 3 ports belong together. But only one board may be connected.
        self.ports = {'any'}

    def send(self, endpoint, data):
        if self.has_wch_driver:
            send_with_wch_driver(str(self.path), endpoint, data)
        elif self.usb_device() is None:
            raise FlashError('The logic analyzer firmware cannot be accessed. It needs the WinUSB driver, which Zadig '
                             'installs. Or hold the KEY button while plugging the board in.')
        else:
            super().send(endpoint, data)

    def usb_device(self):
        def has_product(device):
            try:
                return device.product == self.identity[2]
            except (usb.core.USBError, NotImplementedError, ValueError):
                return False

        return usb.core.find(idVendor=self.identity[0], idProduct=self.identity[1], custom_match=has_product,
                             backend=libusb())

    def tty(self):
        from serial.tools import list_ports
        found = []
        for port in list_ports.comports():
            if (port.vid, port.pid) == self.identity[:2] and port.serial_number == self.serial_number:
                interface = re.search(r':x\.(\d+)$', port.location or '')
                found.append((int(interface[1]) if interface else 0, port.device))
        for number, name in sorted(found):
            if not self.is_black_magic or number == BLACK_MAGIC_UART_INTERFACE:
                return name
        raise FlashError(f'The board at {self.path} has no serial port')


def send_with_wch_driver(instance_id, endpoint, data):
    """Send something through the driver of the chip vendor, which libusb has no support for."""
    interface_class = (ctypes.c_ubyte * 16).from_buffer_copy(bytes.fromhex('df6b7f5ee51c784dbbcfd20c44329f7d'))
    path = ctypes.create_unicode_buffer(1024)
    ctypes.WinDLL('cfgmgr32').CM_Get_Device_Interface_ListW(interface_class, instance_id, path, len(path), 0)
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateFileW.restype = ctypes.c_void_p
    read_and_write, open_existing, control_code, write_pipe = 0xc0000000, 3, 0x223cdc, 0x20000
    device = kernel.CreateFileW(path, read_and_write, 0, None, open_existing, 0, None)
    if device in (None, ctypes.c_void_p(-1).value):
        raise FlashError('Cannot access the board, is another program using it? '
                         f'{ctypes.WinError(ctypes.get_last_error())}')
    try:
        request = struct.pack('<II', write_pipe | (endpoint - 1), len(data)) + data
        reply = ctypes.create_string_buffer(len(request))
        if not kernel.DeviceIoControl(ctypes.c_void_p(device), control_code, request, len(request), reply, len(reply),
                                      ctypes.byref(ctypes.c_ulong()), None):
            raise FlashError(f'Cannot send to the board: {ctypes.WinError(ctypes.get_last_error())}')
    finally:
        kernel.CloseHandle(ctypes.c_void_p(device))


def windows_usb_devices():
    """Get the instance ID, the product name, and the name of the driver of each connected USB device."""
    class PropertyKey(ctypes.Structure):
        _fields_ = [('category', ctypes.c_ubyte * 16), ('number', ctypes.c_ulong)]

    # DEVPKEY_Device_BusReportedDeviceDesc, {540b947e-8b40-45bc-a8a2-6a0b894cbda2} 4
    product_key = PropertyKey((ctypes.c_ubyte * 16).from_buffer_copy(
        bytes.fromhex('7e940b54408bbc45a8a26a0b894cbda2')), 4)
    # DEVPKEY_Device_Service, {a45c254e-df1c-4efd-8020-67d146a850e0} 6
    service_key = PropertyKey((ctypes.c_ubyte * 16).from_buffer_copy(
        bytes.fromhex('4e255ca41cdffd4e802067d146a850e0')), 6)
    filter_enumerator_and_present = 0x1 | 0x100
    manager = ctypes.WinDLL('cfgmgr32')
    size = ctypes.c_ulong()
    manager.CM_Get_Device_ID_List_SizeW(ctypes.byref(size), 'USB', filter_enumerator_and_present)
    names = ctypes.create_unicode_buffer(size.value + 1)
    if manager.CM_Get_Device_ID_ListW('USB', names, size, filter_enumerator_and_present) != 0:
        # A device came or went in between, the next try gets it
        return []

    def text_property(node, key):
        text = ctypes.create_unicode_buffer(256)
        size = ctypes.c_ulong(ctypes.sizeof(text))
        result = manager.CM_Get_DevNode_PropertyW(node, ctypes.byref(key), ctypes.byref(ctypes.c_ulong()), text,
                                                  ctypes.byref(size), 0)
        return text.value if result == 0 else ''

    devices = []
    for instance_id in filter(None, names[:].split('\0')):
        node = ctypes.c_ulong()
        if manager.CM_Locate_DevNodeW(ctypes.byref(node), instance_id, 0) == 0:
            devices.append((instance_id, text_property(node, product_key), text_property(node, service_key)))
    return devices


def find_boards():
    if sys.platform == 'win32':
        return [board for board in (WindowsBoard(*device) for device in windows_usb_devices()) if board.is_known]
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
        board.send(0x01, b'\xae\x00')
        return

    tty = board.tty()
    print(f'Asking the firmware on {tty} to start the bootloader')
    import serial
    try:
        serial.Serial(str(tty), MAGIC_BAUD).close()
    except serial.SerialException as error:
        # It is fine for the board to be gone before this is through, but not to have no access to it
        if error.errno in (errno.EACCES, errno.EBUSY) or (sys.platform == 'win32' and 'could not open' in str(error)):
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
        # Windows allows access to a HID device while its own driver is active
        if sys.platform != 'win32' and device.is_kernel_driver_active(0):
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
                    raise FlashError(f'Cannot access the bootloader, is there a udev rule for 1a86:fe17? {error}')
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
