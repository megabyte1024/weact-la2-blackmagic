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

/* Start-up code for the V5F core of the CH32H417 */

	.macro copy_section lma, start, end
	la a0, \lma
	la a1, \start
	la a2, \end
1:
	bgeu a1, a2, 2f
	lw t0, 0(a0)
	sw t0, 0(a1)
	addi a0, a0, 4
	addi a1, a1, 4
	j 1b
2:
	.endm

	.section .entry, "ax", @progbits
	.global _start
	.type _start, @function
_start:
	csrci mstatus, 8
	.option push
	.option norelax
	la gp, __global_pointer$
	.option pop
	la sp, _stack

	/* Run the Flash at its slowest while we copy from it, as the vendor's start-up code does */
	li s0, 0x40022000
	lw s1, 0(s0)
	ori t0, s1, 3
	sw t0, 0(s0)
	copy_section _itcm_lma, _itcm_start, _itcm_end
	copy_section _data_lma, _data_start, _data_end
	sw s1, 0(s0)

	la a1, _bss_start
	la a2, _bss_end
3:
	bgeu a1, a2, 4f
	sw zero, 0(a1)
	addi a1, a1, 4
	j 3b
4:
	fence.i

	/* Instruction prefetch and cache set-up */
	li t0, 0x1237b3e0
	csrw 0xbc0, t0
	li t0, 7
	csrw 0xbc1, t0
	/*
	 * No interrupt nesting and no hardware register stacking: the interrupt entry points are built by standard GCC,
	 * which does the stacking in software.
	 */
	csrw 0x804, zero
	/* Bits 0 and 1 select a vector table made up of absolute addresses */
	la t0, vector_table
	ori t0, t0, 3
	csrw mtvec, t0
	csrsi mstatus, 8

	call main
5:
	j 5b
	.size _start, .-_start
