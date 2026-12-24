# This file is part of the Black Magic Debug project.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds Black Magic Debug for the WeAct Studio Logic Analyzer V2. The blackmagic submodule has the unmodified upstream
# sources, everything specific to this board is in la2.

project(
	'Black Magic Debug for the WeAct Studio Logic Analyzer V2',
	'c',
	license: 'GPL-3.0-or-later',
	default_options: [
		'c_std=c11',
		'optimization=s',
		'debug=true',
		'warning_level=3',
		'werror=false',
		'b_ndebug=if-release',
	],
	meson_version: '>= 0.63.0',
)

fs = import('fs')
assert(meson.is_cross_build(), 'Add the option --cross-file cross-file/weact-la2.ini')
assert(
	fs.exists('blackmagic/meson.build'),
	'The blackmagic submodule is missing, get it with: git submodule update --init',
)

objcopy = find_program('objcopy')
size = find_program('size')

## Black Magic Debug
## _________________

# This is the version of the submodule. It ends in -dirty if there are changes in there.
version = vcs_tag(
	command: ['git', '-C', meson.project_source_root() / 'blackmagic', 'describe', '--always', '--dirty', '--tags'],
	input: 'blackmagic/src/include/version.h.in',
	output: 'version.h',
	fallback: 'unknown',
)

add_project_arguments('-DCONFIG_POINTER_SIZE=4', language: 'c')

# Upstream's build file for the debug targets expects these two, and provides bmd_targets
is_firmware_build = true
probe = 'weact-la2'
subdir('blackmagic/src/target')

# Keep these in line with src/meson.build and src/platforms/common/meson.build when updating the submodule. Not in here
# are crc32.c, see la2/ch32h4/crc32_generic.c, and aux_serial.c, which la2/ch32h4/aux_serial_ch32h4.c replaces.
bmd_sources = files(
	'blackmagic/src/command.c',
	'blackmagic/src/exception.c',
	'blackmagic/src/gdb_main.c',
	'blackmagic/src/gdb_packet.c',
	'blackmagic/src/hex_utils.c',
	'blackmagic/src/main.c',
	'blackmagic/src/maths_utils.c',
	'blackmagic/src/morse.c',
	'blackmagic/src/platforms/common/jtagtap.c',
	'blackmagic/src/platforms/common/stm32/gdb_if.c',
	'blackmagic/src/platforms/common/swdptap.c',
	'blackmagic/src/platforms/common/syscalls.c',
	'blackmagic/src/platforms/common/usb.c',
	'blackmagic/src/platforms/common/usb_dfu_stub.c',
	'blackmagic/src/platforms/common/usb_serial.c',
	'blackmagic/src/remote.c',
	'blackmagic/src/timing.c',
)

bmd_args = ['-DCONFIG_BMDA=0']
if get_option('debug_output')
	bmd_args += '-DENABLE_DEBUG=1'
endif
if get_option('advertise_noackmode')
	bmd_args += '-DADVERTISE_NOACKMODE=1'
endif
if get_option('rtt_support')
	bmd_sources += files('blackmagic/src/platforms/common/stm32/rtt_if.c', 'blackmagic/src/rtt.c')
	bmd_args += '-DENABLE_RTT=1'
	if get_option('rtt_ident') != ''
		bmd_args += '-DRTT_IDENT=' + get_option('rtt_ident')
	endif
endif

## The board
## _________

# Ours go first, so that the headers in la2/ch32h4 are found in place of the real libopencm3
la2_includes = include_directories('la2/board', 'la2/ch32h4')
bmd_includes = include_directories('blackmagic/src', 'blackmagic/src/include', 'blackmagic/src/platforms/common')

# Leaving out floating point keeps the interrupt handlers from having to save and restore all its registers
arch_args = ['-march=rv32imac_zicsr_zifencei', '-mabi=ilp32']

# The board has three application slots after each other, and an image only runs from the one it was linked for. So
# there is an image for each of them. The Flash is at 0x08000000 for programming, but runs from 0.
slots = [0, 1, 2]
slots_start = 0x6000
slot_size = 0x4c000

# Boot stub for the V3F core. This is what the board's bootloader starts. It has a fixed size, with the firmware for the
# V5F core following right after.
v3f_size = 0x2000
v3f_ld = files('la2/board/v3f/v3f.ld')
v3f_args = arch_args + ['-ffreestanding', '-nostartfiles', '-nostdlib']

firmware_ld = files('la2/board/weact-la2.ld')
firmware_link_args = arch_args + [
	'-lc',
	'-nostartfiles',
	'--specs=nano.specs',
	'--specs=nosys.specs',
	'-Wl,-gc-sections',
]
if get_option('print_memory_usage')
	firmware_link_args += '-Wl,--print-memory-usage'
endif

# Only the linking depends on the slot, so this is here to compile everything just once. The library itself isn't used.
firmware_objects = static_library(
	'blackmagic_weact_la2_objects',
	bmd_sources,
	version,
	'la2/board/platform.c',
	'la2/ch32h4/aux_serial_ch32h4.c',
	'la2/ch32h4/crc32_generic.c',
	'la2/ch32h4/irq.c',
	'la2/ch32h4/serialno.c',
	'la2/ch32h4/startup_v5f.S',
	'la2/ch32h4/timing_ch32h4.c',
	'la2/ch32h4/usbd.c',
	'la2/ch32h4/usbhs.c',
	c_args: arch_args + bmd_args + [
		'-ffunction-sections',
		'-fdata-sections',
		'-DDFU_SERIAL_LENGTH=25',
		# This is NOT an STM32F7. But the shared code only knows the chips supported upstream, and what it does for
		# this one, which has High Speed USB too, is what we need. Look for new uses of it when updating the submodule.
		'-DSTM32F7',
	],
	include_directories: [la2_includes, bmd_includes],
	dependencies: bmd_targets,
	pic: false,
	build_by_default: false,
).extract_all_objects(recursive: true)

foreach slot : slots
	v5f_entry = slots_start + slot * slot_size + v3f_size
	# For the linker scripts, which need this ahead of the -T option
	slot_link_args = [f'-Wl,--defsym=la2_slot=@slot@']

	v3f_elf = executable(
		f'blackmagic_weact_la2_v3f_slot@slot@',
		'la2/board/v3f/main.c',
		'la2/board/v3f/start.S',
		name_suffix: 'elf',
		c_args: v3f_args + [
			f'-DLA2_SLOT_THIS=@slot@U',
			f'-DLA2_V5F_ENTRY=@v5f_entry@U',
		] + get_option('weact_la2_v3f_args'),
		link_args: v3f_args + ['-Wl,--no-warn-rwx-segments'] + slot_link_args + [
			'-T@0@'.format(meson.project_source_root() / 'la2/board/v3f/v3f.ld'),
		],
		link_depends: v3f_ld,
		include_directories: la2_includes,
		pie: false,
	)

	firmware_elf = executable(
		f'blackmagic_weact_la2_firmware_slot@slot@',
		objects: firmware_objects,
		name_suffix: 'elf',
		link_args: firmware_link_args + slot_link_args + [
			'-T@0@'.format(meson.project_source_root() / 'la2/board/weact-la2.ld'),
		],
		link_depends: firmware_ld,
		pie: false,
	)

	# The image for the application slot, with the binaries for both cores
	custom_target(
		output: f'blackmagic_weact_la2_slot@slot@.bin',
		input: [v3f_elf, firmware_elf],
		command: [
			find_program('la2/board/make_image.py'), objcopy, '@INPUT0@', v3f_size.to_string(), '@INPUT1@', '@OUTPUT@',
		],
		build_by_default: true,
	)
endforeach

# This is for the last slot, the others are about the same size
run_target('size', command: [size, '-B', firmware_elf])
