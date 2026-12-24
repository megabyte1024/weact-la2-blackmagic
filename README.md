# Black Magic Debug for the WeAct Studio Logic Analyzer V2

This runs [Black Magic Debug](https://codeberg.org/blackmagic-debug/blackmagic) as an application on the WeAct Studio
Logic Analyzer V2, a CH32H417 based board. It goes into the last of the board's three application slots, so the logic
analyzer (slot 0) and the USB to UART and CMSIS-DAP application (slot 1) stay available. The vendor's bootloader is
neither replaced nor modified.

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

The pins used for SWD and the UART are the same as with the vendor's application in slot 1.

**Mind the IO voltage.** The board can't measure the voltage of the target. The IOs are at 3.3V after every start, so
for a target running from less than that, change it *before* connecting the target. Use either the KEY button or
`monitor io_voltage 1.8`.

## Button and LED

- Pressing KEY shortly steps through the IO voltages: 3.3V, 2.5V, 1.8V, 1.2V.
- Holding KEY for 2 seconds, until the LED turns white, and then releasing it changes to the next application.

| LED                     | Meaning                                                       |
| ----------------------- | ------------------------------------------------------------- |
| Yellow                  | IOs are at 3.3V                                               |
| Orange                  | IOs are at 2.5V                                               |
| Magenta                 | IOs are at 1.8V                                               |
| Red                     | IOs are at 1.2V                                               |
| Blinking blue           | The target is running                                         |
| Green                   | UART activity                                                 |
| Bright red, blinking    | An error in Morse code, `monitor morse` displays it as text   |

## Building

Black Magic Debug itself is a submodule. Get it along with this repository by cloning with `--recurse-submodules`, or
afterwards with:

```sh
git submodule update --init
```

This needs meson, ninja, and a bare metal RISC-V GCC with newlib, such as the
[xPack one](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack), in the `PATH`. Version 15.2 is known to work.

```sh
meson setup build --cross-file cross-file/weact-la2.ini
ninja -C build blackmagic_weact_la2_slot2.bin
```

## Flashing

```sh
la2/board/la2_flash.py build/blackmagic_weact_la2_slot2.bin
```

This needs Python with pyusb and pyserial, and write access to the bootloader's USB device (`1a86:fe17`). It writes to
slot 2 by default, and starts the bootloader by itself from any of the applications: Black Magic Debug does that when
its UART port gets set to 2048 baud, which is the same as what the vendor's applications do, or on a DFU detach request.
WeAct's upgrade tool can write the image too, to address `0x0809e000`.

Connect only one of these boards while doing this. Other devices with the same USB IDs don't matter, the script tells
them apart by their names.

To write an image for another slot, use `--slot 0` or `--slot 1`. This replaces the vendor's logic analyzer (slot 0) or
USB to UART and CMSIS-DAP application (slot 1). An image only runs from the slot it was linked for, which for Black
Magic Debug is slot 2, so an image with another slot in its file name is refused. WeAct's images are in the `Firmware`
folder of [their repository](https://github.com/WeActStudio/WeActStudio.LogicAnalyzerV2), to restore a slot with:

```sh
la2/board/la2_flash.py --slot 0 SLOT0_CH32H417_Logic_Analyzer_APP_v0.2.bin
```

## Recovery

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

When working on the USB code, configure with `-Dweact_la2_v3f_args=-DLA2_USB_TIMEOUT_MS=12000`. That makes the board
return to the bootloader when no host has configured it after 12 seconds.

## Working with the submodule

`blackmagic` has the upstream sources without any changes, and should stay that way. Everything for this board is in
`la2`, and `meson.build` puts the two together. Some things in there are only needed to do without changes upstream:

- The shared code is told that this is an `STM32F7`. What it does for that one fits this board too.
- `la2/ch32h4/crc32_generic.c` keeps it from using the STM32's CRC peripheral.
- `la2/ch32h4/libopencmsis` and `la2/ch32h4/libopencm3/stm32` stand in for headers that it includes for an STM32.
- `usbd.c` limits the polling interval of interrupt endpoints, as the shared code has one too large for High Speed USB.
- The cross file hides `hexdump`, so that the prebuilt flash stubs are used. Building them takes a compiler for Arm.

To update Black Magic Debug:

```sh
git -C blackmagic fetch --tags
git -C blackmagic checkout <commit>
```

Then check whether `meson.build` still lists the right source files, and whether there are new uses of `STM32F7` in the
shared code. Build it, test it on the board, and commit the new state of the submodule.
