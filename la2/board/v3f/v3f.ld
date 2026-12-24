/*
 * This file is part of the Black Magic Debug project.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Linker script for the V3F boot stub, which occupies the first 8KiB of the application slot. meson.build defines
 * la2_slot as the number of the slot to link for.
 */

MEMORY
{
	flash (rx) : ORIGIN = 0x00006000 + la2_slot * 304K, LENGTH = 8K
	ram (rwx) : ORIGIN = 0x20140000, LENGTH = 32K
}

ENTRY(_start)

SECTIONS
{
	.entry : {
		KEEP(*(.entry))
		. = ALIGN(4);
	} >flash

	.text : {
		_text_start = .;
		*(.text .text.*)
		*(.rodata .rodata.* .srodata .srodata.*)
		*(.data .data.*)
		PROVIDE(__global_pointer$ = . + 0x800);
		*(.sdata .sdata.*)
		. = ALIGN(4);
		_text_end = .;
	} >ram AT >flash
	_text_lma = LOADADDR(.text);

	.bss (NOLOAD) : {
		_bss_start = .;
		*(.sbss .sbss.* .bss .bss.* COMMON)
		. = ALIGN(4);
		_bss_end = .;
	} >ram

	_stack = ORIGIN(ram) + LENGTH(ram);
}
