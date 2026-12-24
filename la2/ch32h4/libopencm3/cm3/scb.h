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

/* System reset, under the name the code shared with the Cortex-M based platforms uses */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_SCB_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_SCB_H

#include "ch32h4.h"

static inline void __attribute__((noreturn)) scb_reset_system(void)
{
	__asm__ volatile("fence" : : : "memory");
	PFIC_CFGR = PFIC_CFGR_KEY3 | PFIC_CFGR_SYSRESET;
	while (true)
		continue;
}

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_CM3_SCB_H */
