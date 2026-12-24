# Black Magic Debug for the WeAct Studio Logic Analyzer V2

This runs [Black Magic Debug](https://codeberg.org/blackmagic-debug/blackmagic) as an application on the WeAct Studio
Logic Analyzer V2, a CH32H417 based board.

## Connections

| Board | Function  | Direction | Notes                                               |
| ----- | --------- | --------- | --------------------------------------------------- |
| D2    | UART RX   | input     | Connect to the target's TX, has a pull-up           |
| D3    | UART TX   | output    | Connect to the target's RX                          |
| D4    | TDO       | input     | Has a pull-up                                       |
| D5    | TDI       | output    |                                                     |
| D6    | SWCLK/TCK | output    |                                                     |
| D7    | nRST      | both      | Only ever driven low, has a pull-up                 |
| D8    | SWDIO/TMS | both      | Has a pull-up when not driven                       |
| GND   | GND       |           | Always connect this                                 |

The pins used for SWD and the UART are the same as with the vendor's USB to UART and CMSIS-DAP application.

**Mind the IO voltage.** The board can't measure the voltage of the target. The IOs are at 3.3V after every start, so
for a target running from less than that, change it *before* connecting the target. Use either the KEY button or
`monitor io_voltage 1.8`.

## Button and LED

- Pressing KEY briefly steps through the IO voltages: 3.3V, 2.5V, 1.8V, 1.2V.
- Holding KEY for 2 seconds, until the LED turns white, and then releasing it changes to the next application.
  Empty slots are skipped.

| LED                     | Meaning                                                       |
| ----------------------- | ------------------------------------------------------------- |
| Yellow                  | IOs are at 3.3V                                               |
| Orange                  | IOs are at 2.5V                                               |
| Magenta                 | IOs are at 1.8V                                               |
| Red                     | IOs are at 1.2V                                               |
| Blinking blue           | The target is running                                         |
| Green                   | UART activity                                                 |
| Bright red, blinking    | An error in Morse code, `monitor morse` displays it as text   |

## Prerequisites

Linux or Windows. Building needs:

- Git, to fetch this repository and Black Magic Debug
- Meson 0.63 or newer, and Ninja
- The [xPack GNU RISC-V Embedded GCC](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases), tested with
  15.2.0

Writing the firmware to the board needs Python 3 with pyusb and pyserial, and on Windows also with libusb-package.

### Linux

On Debian-based distributions, this installs everything but the compiler:

```sh
sudo apt install git meson ninja-build python3-usb python3-serial
```

Unpack the compiler in any folder, and add its `bin` folder to your `PATH`:

```sh
export PATH="$PATH:/path/to/xpack-riscv-none-elf-gcc-15.2.0-1/bin"
```

### Windows

This installs everything but the compiler and the Python packages, for example:

```bat
winget install Git.Git
winget install mesonbuild.meson
winget install Ninja-build.Ninja
winget install Python.Python.3.14
```

Then open a new terminal, and install the Python packages:

```bat
python -m pip install pyusb pyserial libusb-package
```

Unpack the compiler in any folder, and add its `bin` folder to your `PATH`. For the current terminal only, in
PowerShell:

```powershell
$env:PATH += ";C:\path\to\xpack-riscv-none-elf-gcc-15.2.0-1\bin"
```

In the Command Prompt:

```bat
set "PATH=%PATH%;C:\path\to\xpack-riscv-none-elf-gcc-15.2.0-1\bin"
```

### Windows drivers

The bootloader, Black Magic Debug, and WeAct's USB to UART application work with the drivers that come with Windows 10
and newer. If the board is running logic analyzer firmware, the flash script works with either the chip vendor's driver
("USB CH372/CH375" in the Device Manager) or WinUSB, which [Zadig](https://zadig.akeo.ie/) can install. With neither of
them, start the bootloader by hand, see [Recovery](#recovery).

### Linux permissions

Allow your user to access the board, for example with a file `/etc/udev/rules.d/60-weact-la2.rules`:

```
# Bootloader
SUBSYSTEM=="usb", ATTR{idVendor}=="1a86", ATTR{idProduct}=="fe17", TAG+="uaccess"
# WeAct's logic analyzer
SUBSYSTEM=="usb", ATTR{idVendor}=="1a86", ATTR{idProduct}=="5537", TAG+="uaccess"
# WeAct's USB to UART and CMSIS-DAP application, and their example
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="554[012]", TAG+="uaccess"
# Black Magic Debug
SUBSYSTEM=="tty", ATTRS{idVendor}=="1d50", ATTRS{idProduct}=="6018", TAG+="uaccess"
```

Then run `sudo udevadm control --reload`, and plug the board in again.

## How to compile

The commands are the same on Linux and Windows:

```sh
git clone --recurse-submodules https://github.com/megabyte1024/weact-la2-blackmagic.git
cd weact-la2-blackmagic
meson setup build --cross-file cross-file/weact-la2.ini
ninja -C build
```

Black Magic Debug itself is a submodule. If you cloned without `--recurse-submodules`, get it with
`git submodule update --init`.

The board has three application slots, and an image only runs from the one it was linked for. So this makes one for each
of them: `build/blackmagic_weact_la2_slot0.bin`, `..._slot1.bin`, and `..._slot2.bin`.

## Install

Connect the board, and no other one of the same kind. This writes Black Magic Debug to slot 1, and starts it:

```sh
python3 la2/board/la2_flash.py
```

On Windows, write `python` instead of `python3`, here and below.

It builds the image first if that isn't up to date. Use `--slot` for another slot. **This replaces the application in
that slot:**

| Slot        | Address      | What the board ships with there                |
| ----------- | ------------ | ---------------------------------------------- |
| 0           | `0x08006000` | WeAct's logic analyzer                         |
| 1 (default) | `0x08052000` | WeAct's USB to UART and CMSIS-DAP application  |
| 2           | `0x0809e000` | WeAct's example for writing own applications   |

The board then starts the slot which was written last. The script gets it from any of the applications to the bootloader
by itself. Other devices with the same USB IDs don't matter, it tells them apart by their names. WeAct's
[upgrade tool](https://github.com/WeActStudio/CH32H417_LogicAnalyzer_Upgrade/releases) can write the images too, to the
address of their slot.

### Back to WeAct's firmware

To write an existing image instead of building one, give its file name. WeAct's images are in the `Firmware` folder of
[their repository](https://github.com/WeActStudio/WeActStudio.LogicAnalyzerV2). For the logic analyzer in slot 0:

```sh
python3 la2/board/la2_flash.py --slot 0 SLOT0_CH32H417_Logic_Analyzer_APP_v0.2.bin
```

If the file name has the number of another slot than the chosen one in it, the script refuses to write the image.

### Recovery

If the firmware doesn't start up, or stops responding for 3 seconds, the board returns to the bootloader by itself.
It can also be started by hand: hold KEY while plugging the board in, release it once the LED lights up, and don't press
it again. The board then stays in the bootloader, so just flash it again.

## Limitations

- No SWO/trace support, and no power supply for or voltage measurement of the target.
- The lowest baud rate of the UART is 2194.
- This needs a USB 2.0 High Speed connection, and doesn't work on a Full Speed one.

## How it works

The CH32H417 has two RISC-V cores. The bootloader starts the slower V3F, which runs the small stub in `la2/board/v3f`.
That sets up the clocks, starts Black Magic Debug on the V5F, and then takes care of the button, the LED, and the IO
voltage. The two share the few words of memory declared in `la2/board/shared.h`. `make_image.py` merges the binaries of
both into one.

Black Magic Debug uses libopencm3 for its other probes, which has no support for this chip. `la2/ch32h4` has its own USB
code instead: `usbhs.c` drives the controller and `usbd.c` handles the control requests. The headers in
`la2/ch32h4/libopencm3` give the code shared by all probes the names that it expects from libopencm3.

Black Magic Debug restarts to the bootloader when its UART port gets set to 2048 baud, which is the same as what the
vendor's applications do, or on a DFU detach request.

When working on the USB code, configure with `-Dweact_la2_v3f_args=-DLA2_USB_TIMEOUT_MS=12000`. That makes the board
return to the bootloader when no host has configured it after 12 seconds.

## Working with the submodule

`blackmagic` is a [fork](https://github.com/megabyte1024/blackmagic) of Black Magic Debug. Its branch `main` has the
upstream sources, plus changes that are useful for all probes. These are not upstream yet:

- Writing the special registers of a Cortex-M, such as `psp` or `primask`, changed FPU registers instead.
- Writing the FPU registers `d0` to `d15` was refused.
- A Cortex-M could not be resumed properly after a hard fault, and stepping on from one made GDB hang.
- Faults were not recognized on a Cortex-M0 or M0+.
- The semihosting call `SYS_HEAPINFO` wrote its result to the wrong address.
- Support for the Infineon XMC1000 series, including its Flash. It used to need a power cycle after a reset.
- Support for the Flash of the Qorvo PAC55xx series.

Don't put anything else in there. Everything for this board is in `la2`, and `meson.build` puts the two together. Some
things in there are only needed to do without changes for this board in the submodule:

- The shared code is told that this is an `STM32F7`. What it does for that one fits this board too.
- `la2/ch32h4/crc32_generic.c` keeps it from using the STM32's CRC peripheral.
- `la2/ch32h4/libopencmsis` and `la2/ch32h4/libopencm3/stm32` stand in for headers that it includes for an STM32.
- `usbd.c` limits the polling interval of interrupt endpoints, as the shared code has one too large for High Speed USB.
- The cross file hides `hexdump`, so that the prebuilt flash stubs are used. Building them takes a compiler for Arm.

To update Black Magic Debug:

```sh
git -C blackmagic fetch --tags https://codeberg.org/blackmagic-debug/blackmagic.git main
git -C blackmagic switch main
git -C blackmagic merge <commit>
```

Then check whether `meson.build` still lists the right source files, and whether there are new uses of `STM32F7` in the
shared code. Build it and test it on the board. Push the submodule to the fork before committing its new state here, or
else nobody can clone this repository with it.

## License

GPL-3.0-or-later, see `COPYING`. Black Magic Debug is a separate project, parts of which are under the BSD-3-Clause or
MIT license, see `COPYING-BSD` and `COPYING-MIT` in the `blackmagic` folder. The bootloader protocol in `la2_flash.py`
comes from WeAct Studio's [upgrade tool](https://github.com/WeActStudio/CH32H417_LogicAnalyzer_Upgrade), which is
GPL-3.0-or-later too.
