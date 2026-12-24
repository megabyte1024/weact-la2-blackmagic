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
 * Linker script for Black Magic Debug on the V5F core of the WeAct Studio Logic Analyzer V2.
 *
 * This lives in one of the board's three application slots of 304KiB each, starting from 0x00006000. meson.build
 * defines la2_slot as the number of the one to link for. The first 8KiB of the slot are taken by the V3F's boot stub.
 * NB: The Flash is at 0x08000000 for programming, but runs from 0.
 */

MEMORY
{
	flash (rx) : ORIGIN = 0x00006000 + la2_slot * 304K + 8K, LENGTH = 296K
	itcm (rwx) : ORIGIN = 0x200a0000, LENGTH = 128K
	dtcm (rw) : ORIGIN = 0x200c0000, LENGTH = 256K
}

ENTRY(_start)

_stack_size = 32K;

SECTIONS
{
	.entry : {
		KEEP(*(.entry))
		. = ALIGN(4);
	} >flash

	/*
	 * Run everything that's performance relevant from tightly coupled memory. That's all of the code, except for
	 * the drivers for specific targets.
	 */
	.itcm : {
		_itcm_start = .;
		*(EXCLUDE_FILE(*src_target_*) .text EXCLUDE_FILE(*src_target_*) .text.*)
		*src_target_adi*.o(.text .text.*)
		*src_target_cortex.c.o(.text .text.*)
		*src_target_cortexm.c.o(.text .text.*)
		*src_target_gdb*.o(.text .text.*)
		*src_target_jtag*.o(.text .text.*)
		*src_target_riscv*.o(.text .text.*)
		*src_target_swd*.o(.text .text.*)
		*src_target_target*.o(.text .text.*)
		. = ALIGN(4);
		_itcm_end = .;
	} >itcm AT >flash
	_itcm_lma = LOADADDR(.itcm);

	.text : {
		*(.text .text.*)
		. = ALIGN(4);
	} >flash

	.data : {
		_data_start = .;
		/* Interrupt vector table first, as it has large alignment requirements */
		*(.rodata.vector_table)
		*(.rodata .rodata.*)
		*(.data .data.*)
		PROVIDE(__global_pointer$ = . + 0x800);
		*(.srodata .srodata.*)
		*(.sdata .sdata.*)
		. = ALIGN(4);
		_data_end = .;
	} >dtcm AT >flash
	_data_lma = LOADADDR(.data);

	.bss (NOLOAD) : {
		_bss_start = .;
		*(.sbss .sbss.*)
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(16);
		_bss_end = .;
	} >dtcm

	end = .;
	heap_start = .;
	_stack = ORIGIN(dtcm) + LENGTH(dtcm);
	heap_end = _stack - _stack_size;
	ASSERT(heap_end - heap_start >= 32K, "Not enough memory left for the heap")
}
