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
#include "general.h"
#include "platform.h"
#include "morse.h"
#include "usb.h"
#include "ch32h4.h"
#include "timing_ch32h4.h"

#include <libopencm3/cm3/nvic.h>

bool running_status = false;
uint32_t target_clk_divider = 0;

/* Only ever written by the SysTick interrupt, and 32 bit loads and stores are atomic */
static volatile uint32_t time_ms = 0;
static size_t morse_tick = 0;

static void usb_config_morse_msg_update(void)
{
	if (usb_config_is_updated()) {
		if (usb_config == 0)
			morse("NO USB HOST.", true);
		else
			morse(NULL, false);

		usb_config_clear_updated();
	}
}

void platform_timing_init(void)
{
	SYSTICK_CTLR(SYSTICK1_BASE) = 0U;
	SYSTICK_CNT(SYSTICK1_BASE) = 0U;
	SYSTICK_CMP(SYSTICK1_BASE) = (CH32H4_HCLK_FREQUENCY / SYSTICKHZ) - 1U;
	SYSTICK_ISR &= ~SYSTICK_ISR_V5F;
	SYSTICK_CTLR(SYSTICK1_BASE) =
		SYSTICK_CTLR_EN | SYSTICK_CTLR_INTEN | SYSTICK_CTLR_HCLK | SYSTICK_CTLR_RELOAD;
	nvic_enable_irq(CH32H4_SYSTICK1_IRQ);
}

void platform_delay(const uint32_t ms)
{
	platform_timeout_s timeout;
	platform_timeout_set(&timeout, ms);
	while (!platform_timeout_is_expired(&timeout))
		continue;
}

void sys_tick_handler(void)
{
	SYSTICK_ISR &= ~SYSTICK_ISR_V5F;
	time_ms += SYSTICKMS;
	platform_heartbeat();

	if (morse_tick >= MORSECNT) {
		usb_config_morse_msg_update();
		SET_ERROR_STATE(morse_update());
		morse_tick = 0;
	} else
		++morse_tick;
}

uint32_t platform_time_ms(void)
{
	return time_ms;
}

/*
 * Having delay loops costs the bit-banging routines BITBANG_DIVIDER_OFFSET cycles per bit, and each of their iterations
 * BITBANG_DIVIDER_FACTOR more. Loops with no iterations, and not having loops at all, are special cases.
 */
static uint32_t bitbang_cycles(const uint32_t divider)
{
	if (divider == UINT32_MAX)
		return BITBANG_NO_DELAY_CYCLES;
	if (divider == 0U)
		return BITBANG_0_DELAY_CYCLES;
	const uint64_t cycles = ((uint64_t)divider * BITBANG_DIVIDER_FACTOR) + BITBANG_DIVIDER_OFFSET;
	return (uint32_t)MIN(cycles, CH32H4_V5F_FREQUENCY);
}

void platform_max_frequency_set(const uint32_t frequency)
{
	/* As slow as possible. Limit that to 1Hz, anything beyond is of no use to anybody. */
	if (!frequency) {
		target_clk_divider = CH32H4_V5F_FREQUENCY / BITBANG_DIVIDER_FACTOR;
		return;
	}
	/* Go for the fastest setting which does not exceed what was asked for */
	const uint32_t cycles = (CH32H4_V5F_FREQUENCY + frequency - 1U) / frequency;
	if (cycles <= BITBANG_NO_DELAY_CYCLES)
		target_clk_divider = UINT32_MAX;
	else if (cycles <= BITBANG_0_DELAY_CYCLES)
		target_clk_divider = 0U;
	else if (cycles <= BITBANG_DIVIDER_OFFSET + BITBANG_DIVIDER_FACTOR)
		target_clk_divider = 1U;
	else
		target_clk_divider = (cycles - BITBANG_DIVIDER_OFFSET + BITBANG_DIVIDER_FACTOR - 1U) / BITBANG_DIVIDER_FACTOR;
}

uint32_t platform_max_frequency_get(void)
{
	return CH32H4_V5F_FREQUENCY / bitbang_cycles(target_clk_divider);
}
