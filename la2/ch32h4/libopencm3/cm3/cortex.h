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

/* Masking of interrupts, under the names the code shared with the Cortex-M based platforms uses */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_CORTEX_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_CORTEX_H

#include <stdint.h>

/* The machine mode interrupt enable bit of the mstatus CSR */
#define MSTATUS_MIE 8

static inline void cm_disable_interrupts(void)
{
	__asm__ volatile("csrci mstatus, %0" : : "i"(MSTATUS_MIE) : "memory");
}

static inline uint32_t interrupts_suspend(void)
{
	uint32_t mstatus;
	__asm__ volatile("csrrci %0, mstatus, %1" : "=r"(mstatus) : "i"(MSTATUS_MIE) : "memory");
	return mstatus & MSTATUS_MIE;
}

static inline void interrupts_resume(const uint32_t *const enabled)
{
	__asm__ volatile("csrs mstatus, %0" : : "r"(*enabled) : "memory");
}

/* Keeps interrupts off from here to the end of the enclosing block */
#define CM_ATOMIC_CONTEXT() \
	__attribute__((unused, cleanup(interrupts_resume))) const uint32_t interrupts_enabled = interrupts_suspend()

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_CORTEX_H */
