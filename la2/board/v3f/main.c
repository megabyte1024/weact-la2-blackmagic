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
 * Boot stub for the V3F, the core the CH32H417 starts up on.
 *
 * Sets up the clocks and power, starts Black Magic Debug proper on the faster V5F core and then looks after the
 * board's user interface: the KEY button, the WS2812 LED and the DAC which defines the IO voltage of D0 to D15.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include <libopencm3/cm3/scb.h>

#include "ch32h4.h"
#include "gpio.h"
#include "shared.h"

#define CYCLES_PER_US (CH32H4_HCLK_FREQUENCY / 1000000U)
#define CYCLES_PER_MS (CH32H4_HCLK_FREQUENCY / 1000U)

/* KEY is on PE1, and reads high when pressed */
#define KEY_PORT GPIOE
#define KEY_PIN  1U
/* The LED's data input is on PC2 */
#define LED_PORT GPIOC
#define LED_PIN  2U
/* DAC output 2, which controls the IO voltage regulator, is on PA5 */
#define DAC_PORT GPIOA
#define DAC_PIN  5U

#define KEY_DEBOUNCE_MS 30U
#define KEY_HOLD_MS     2000U
#define LED_REFRESH_MS  20U

/* How long the V5F may take to start up, and may then be unresponsive for, before we go back to the bootloader */
#define HEARTBEAT_TIMEOUT_MS 3000U
/*
 * Development aid: when non-zero, return to the bootloader if no USB host configures the probe in this many
 * milliseconds, so a broken USB stack can be replaced without having to touch the board.
 */
#ifndef LA2_USB_TIMEOUT_MS
#define LA2_USB_TIMEOUT_MS 0U
#endif

/* Where the V5F's image starts. Must be 1KiB aligned. */
#ifndef LA2_V5F_ENTRY
#error "LA2_V5F_ENTRY must be defined"
#endif
/* The application slot this is built for */
#ifndef LA2_SLOT_THIS
#error "LA2_SLOT_THIS must be defined"
#endif

typedef struct io_level {
	/* In units of 0.1V */
	uint8_t voltage;
	uint8_t red;
	uint8_t green;
	uint8_t blue;
} io_level_s;

/* The voltages and their colors are the ones used by the board's stock firmware */
static const io_level_s io_levels[] = {
	{33U, 20U, 20U, 0U},
	{25U, 24U, 10U, 0U},
	{18U, 20U, 0U, 20U},
	{12U, 24U, 0U, 0U},
};
#define IO_LEVEL_COUNT (sizeof(io_levels) / sizeof(io_levels[0]))

static uint32_t cycles(void)
{
	return SYSTICK_CNT(SYSTICK0_BASE);
}

static void wait_for(volatile uint32_t *const reg, const uint32_t mask, const uint32_t value)
{
	/* If this never becomes true, the watchdog takes us back to the bootloader */
	while ((*reg & mask) != value)
		continue;
}

static void watchdog_start(void)
{
	/* Clocked by the ~40kHz LSI: divided by 64 and counting from 4095 this gives us around 6.5 seconds */
	IWDG_CTLR = IWDG_KEY_START;
	IWDG_CTLR = IWDG_KEY_UNLOCK;
	IWDG_PSCR = 4U;
	IWDG_RLDR = 0xfffU;
	IWDG_CTLR = IWDG_KEY_RELOAD;
}

static void __attribute__((noreturn)) reset_to(const uint32_t request)
{
	LA2_BOOT_REQUEST = request;
	__asm__ volatile("fence" ::: "memory");
	scb_reset_system();
}

/* No application starts with the same word over and over, but erased Flash does, whatever that reads as */
static bool slot_is_empty(const uint32_t slot)
{
	const volatile uint32_t *const words = (const volatile uint32_t *)(LA2_SLOTS_START + slot * LA2_SLOT_SIZE);
	for (size_t i = 1U; i < 16U; ++i) {
		if (words[i] != words[0])
			return false;
	}
	return true;
}

/* Start the application in the next slot that has one. Returns only if there is no other than this one. */
static void next_application(void)
{
	for (uint32_t i = 1U; i < LA2_SLOT_COUNT; ++i) {
		const uint32_t slot = (LA2_SLOT_THIS + i) % LA2_SLOT_COUNT;
		if (!slot_is_empty(slot))
			reset_to(LA2_BOOT_SLOT(slot));
	}
}

static void power_init(void)
{
	RCC_HB2PCENR |= RCC_HB2_AFIO | RCC_HB2_GPIO_ALL;
	RCC_HB1PCENR |= RCC_HB1_PWR | RCC_HB1_DAC | RCC_HB1_SWPMI;

	/*
	 * Turn SWD off as its pins are shared with USB 2.0's D+ and D-, and make sure that the IOs are not in their
	 * low voltage only mode as we're going to run them from up to 3.3V.
	 * The SWJ field reads back as garbage, so it has to be written along with everything else.
	 */
	AFIO_PCFR1 = (AFIO_PCFR1 & ~(AFIO_PCFR1_SWJ_MASK | AFIO_PCFR1_HSLV_MASK)) | AFIO_PCFR1_SWJ_OFF;

	/* Hand PC6 (D9) back to the GPIO controller */
	SWPMI_OR |= SWPMI_OR_TBYP;

	/* The board provides both the 1.2V and the IO supplies from external regulators, so turn the internal ones down */
	SYS_CFGR0 = (SYS_CFGR0 & ~SYS_CFGR0_VDD12_MASK) | SYS_CFGR0_VDD12_EXT;
	PWR_CTLR |= PWR_CTLR_VIO_SWCR;
	PWR_CTLR &= ~PWR_CTLR_VSEL_VIO18;
	PWR_CTLR |= PWR_CTLR_VIO18_MODE5;
}

static void clock_init(void)
{
	/* Get back to running from the internal oscillator with everything else off, whatever the bootloader left us with */
	RCC_CTLR |= RCC_CTLR_HSION;
	RCC_CFGR0 &= 0x305c0000U;
	wait_for(&RCC_CFGR0, RCC_CFGR0_SWS_MASK, 0U);
	RCC_CFGR0 &= ~(1U << 22U);
	RCC_PLLCFGR &= ~RCC_PLLCFGR_SYSGATE;
	RCC_CTLR &= 0x6aa6ffffU;
	RCC_CTLR &= ~(1U << 18U);
	RCC_PLLCFGR = (RCC_PLLCFGR & 0x0fffc000U) | 4U;
	RCC_INTR = 0x00ff0000U;
	RCC_CFGR2 &= 0x0c600000U;
	RCC_PLLCFGR2 = (RCC_PLLCFGR2 & 0xfff0e080U) | 0x00080020U;

	/* Undocumented analog trims, these are the values the vendor's start-up code uses on every part of this family */
	MMIO32(0x4002a010U) = (MMIO32(0x4002a010U) & ~0xffU) | 0x1bU;
	MMIO32(0x4002a014U) = (MMIO32(0x4002a014U) & ~0x3fU) | 0x0eU;

	/* 25MHz crystal times 11.5 gives 287.5MHz */
	RCC_CTLR |= RCC_CTLR_HSEON;
	wait_for(&RCC_CTLR, RCC_CTLR_HSERDY, RCC_CTLR_HSERDY);
	RCC_PLLCFGR = (RCC_PLLCFGR & ~(RCC_PLLCFGR_MUL_MASK | RCC_PLLCFGR_SRC_MASK | RCC_PLLCFGR_SRCDIV_MASK)) |
		RCC_PLLCFGR_MUL_11_5 | RCC_PLLCFGR_SRC_HSE;
	wait_for(&RCC_PLLCFGR, RCC_PLLCFGR_SRC_MASK, RCC_PLLCFGR_SRC_HSE);
	RCC_CTLR |= RCC_CTLR_PLLON;
	wait_for(&RCC_CTLR, RCC_CTLR_PLLRDY, RCC_CTLR_PLLRDY);
	RCC_PLLCFGR &= ~(RCC_PLLCFGR_SYSGATE | RCC_PLLCFGR_SYSSEL_MASK);
	wait_for(&RCC_PLLCFGR, RCC_PLLCFGR_SYSSEL_MASK, 0U);

	/* The V5F runs at the full speed, the V3F and all peripherals at half of that and the Flash at 1/8th */
	RCC_CFGR0 = (RCC_CFGR0 & ~(RCC_CFGR0_HPRE_MASK | RCC_CFGR0_FPRE_MASK)) | RCC_CFGR0_FPRE_DIV2;
	FLASH_ACTLR = (FLASH_ACTLR & ~FLASH_ACTLR_SCK_MASK) | FLASH_ACTLR_SCK_DIV4;
	RCC_PLLCFGR |= RCC_PLLCFGR_SYSGATE;
	RCC_CFGR0 = (RCC_CFGR0 & ~RCC_CFGR0_SW_MASK) | RCC_CFGR0_SW_PLL;
	wait_for(&RCC_CFGR0, RCC_CFGR0_SWS_MASK, RCC_CFGR0_SWS_PLL);
}

static void io_voltage_set(const uint32_t voltage)
{
	/* The regulator's output goes down as the DAC's goes up, spanning 3.3V */
	DAC_R12BDHR2 = 4095U - ((voltage * 4095U) / 33U);
	la2_shared->io_voltage = voltage;
}

static void led_send(const uint32_t grb)
{
	/*
	 * 800kHz, with an active time of 0.4us for a 0 and 0.9us for a 1. The board inverts the signal on its way to the
	 * LED, so this has to be active low and idle high, or else the LED never sees the pause it needs to take over a color.
	 */
	for (uint32_t mask = 1U << 23U; mask; mask >>= 1U) {
		const uint32_t active = (grb & mask) ? (CYCLES_PER_US * 9U) / 10U : (CYCLES_PER_US * 4U) / 10U;
		const uint32_t start = cycles();
		GPIO_BCR(LED_PORT) = GPIO_PIN(LED_PIN);
		while (cycles() - start < active)
			continue;
		GPIO_BSHR(LED_PORT) = GPIO_PIN(LED_PIN);
		while (cycles() - start < (CYCLES_PER_US * 5U) / 4U)
			continue;
	}
}

static uint32_t rgb(const uint32_t red, const uint32_t green, const uint32_t blue)
{
	return (green << 16U) | (red << 8U) | blue;
}

static uint32_t led_color(const uint32_t now, const bool switch_slot, const io_level_s *const level)
{
	const uint32_t status = la2_shared->status;
	/* KEY has been held for long enough: release it to change to the next application */
	if (switch_slot)
		return rgb(24U, 24U, 24U);
	/* These two blink on top of whatever else is going on, using colors without red so as to not look like a voltage */
	if (status & LA2_STATUS_UART)
		return rgb(0U, 24U, 0U);
	if ((status & LA2_STATUS_RUN) && (now & 256U))
		return rgb(0U, 0U, 32U);
	if (status & LA2_STATUS_ERROR)
		return rgb(64U, 0U, 0U);
	return rgb(level->red, level->green, level->blue);
}

int main(void)
{
	/* Should anything up to the point where the main loop clears this go wrong, end up in the bootloader */
	LA2_BOOT_REQUEST = LA2_BOOT_IAP;
	watchdog_start();
	la2_shared->heartbeat = 0U;
	la2_shared->status = 0U;
	la2_shared->io_voltage_request = 0U;

	power_init();
	clock_init();
	SYSTICK_CTLR(SYSTICK0_BASE) = SYSTICK_CTLR_EN | SYSTICK_CTLR_HCLK;

	gpio_mode(DAC_PORT, DAC_PIN, GPIO_MODE_ANALOG);
	DAC_CTLR = (DAC_CTLR & ~DAC_CTLR_MASK2) | DAC_CTLR_EN2;
	size_t level = 0U;
	io_voltage_set(io_levels[level].voltage);

	gpio_clear(KEY_PORT, GPIO_PIN(KEY_PIN));
	gpio_mode(KEY_PORT, KEY_PIN, GPIO_MODE_PULL);
	gpio_set(LED_PORT, GPIO_PIN(LED_PIN));
	gpio_mode(LED_PORT, LED_PIN, GPIO_MODE_OUTPUT);
	gpio_speed(LED_PORT, LED_PIN, GPIO_SPEED_MEDIUM);

	/* Start the V5F. From here on the RCC and AFIO registers belong to that core. */
	__asm__ volatile("fence" ::: "memory");
	PFIC_WAKEIP_V5F = LA2_V5F_ENTRY;
	PFIC_SCTLR |= PFIC_SCTLR_WAKE_V5F;

	uint32_t now = 0U;
	uint32_t last_tick = cycles();
	uint32_t last_heartbeat = 0U;
	uint32_t heartbeat_time = 0U;
	uint32_t led_time = 0U;
	bool started = false;
	/* Ignore a KEY that's already down, it was used in the bootloader */
	bool key_armed = false;
	uint32_t key_time = 0U;

	while (true) {
		if (cycles() - last_tick < CYCLES_PER_MS)
			continue;
		last_tick += CYCLES_PER_MS;
		++now;

		/* Keep an eye on the V5F */
		const uint32_t heartbeat = la2_shared->heartbeat;
		if (heartbeat != last_heartbeat) {
			last_heartbeat = heartbeat;
			heartbeat_time = now;
			IWDG_CTLR = IWDG_KEY_RELOAD;
			if (!started) {
				started = true;
				LA2_BOOT_REQUEST = 0U;
			}
		} else if (now - heartbeat_time > HEARTBEAT_TIMEOUT_MS)
			reset_to(LA2_BOOT_IAP);
#if LA2_USB_TIMEOUT_MS
		if (now > LA2_USB_TIMEOUT_MS && !(la2_shared->status & LA2_STATUS_USB_UP))
			reset_to(LA2_BOOT_IAP);
#endif

		/* A short press on KEY changes the IO voltage, a long one the application */
		if (gpio_get(KEY_PORT, GPIO_PIN(KEY_PIN))) {
			if (key_armed && key_time < KEY_HOLD_MS)
				++key_time;
		} else {
			if (key_time >= KEY_HOLD_MS)
				next_application();
			else if (key_time >= KEY_DEBOUNCE_MS) {
				level = (level + 1U) % IO_LEVEL_COUNT;
				io_voltage_set(io_levels[level].voltage);
			}
			key_time = 0U;
			key_armed = true;
		}

		const uint32_t request = la2_shared->io_voltage_request;
		if (request) {
			for (size_t i = 0U; i < IO_LEVEL_COUNT; ++i) {
				if (io_levels[i].voltage == request) {
					level = i;
					io_voltage_set(request);
				}
			}
			la2_shared->io_voltage_request = 0U;
		}

		if (now - led_time >= LED_REFRESH_MS) {
			led_time = now;
			led_send(led_color(now, key_time >= KEY_HOLD_MS, &io_levels[level]));
		}
	}
}
