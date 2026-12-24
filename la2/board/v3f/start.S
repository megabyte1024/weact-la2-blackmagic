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
 * Entry point of the application slot, run by the V3F core straight from Flash. Copies the rest of the boot stub
 * to RAM so that this core never competes with the V5F for the Flash, and continues there.
 */

	.section .entry, "ax", @progbits
	.global _start
	.type _start, @function
_start:
	/* Interrupts stay disabled forever on this core */
	csrci mstatus, 8
	.option push
	.option norelax
	la gp, __global_pointer$
	.option pop
	la sp, _stack
	la a0, _text_lma
	la a1, _text_start
	la a2, _text_end
1:
	bgeu a1, a2, 2f
	lw t0, 0(a0)
	sw t0, 0(a1)
	addi a0, a0, 4
	addi a1, a1, 4
	j 1b
2:
	la a1, _bss_start
	la a2, _bss_end
3:
	bgeu a1, a2, 4f
	sw zero, 0(a1)
	addi a1, a1, 4
	j 3b
4:
	fence.i
	la t0, main
	jr t0
	.size _start, .-_start
