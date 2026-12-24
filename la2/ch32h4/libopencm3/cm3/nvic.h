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

/* Access to the PFIC, WCH's interrupt controller, under the names the code shared with Cortex-M based platforms uses */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_NVIC_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_NVIC_H

#include <stdint.h>
#include "ch32h4.h"

static inline void nvic_enable_irq(const uint8_t irq)
{
	/* Whatever was done while the interrupt could not happen must be visible to its handler */
	__asm__ volatile("fence" : : : "memory");
	PFIC_IENR(irq / 32U) = 1U << (irq % 32U);
}

static inline void nvic_disable_irq(const uint8_t irq)
{
	PFIC_IRER(irq / 32U) = 1U << (irq % 32U);
	/* Without this the interrupt could still happen for a few more instructions */
	__asm__ volatile("fence\n\tfence.i" : : : "memory");
}

static inline uint8_t nvic_get_active_irq(const uint8_t irq)
{
	return (PFIC_IACTR(irq / 32U) >> (irq % 32U)) & 1U;
}

static inline void nvic_set_priority(const uint8_t irq, const uint8_t priority)
{
	PFIC_IPRIOR(irq) = priority;
}

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_NVIC_H */
