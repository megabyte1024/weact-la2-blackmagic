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

/* This file implements the platform specific functions for the WeAct Studio Logic Analyzer V2. */

#include "general.h"
#include "platform.h"
#include "usb.h"
#include "aux_serial.h"
#include "gdb_packet.h"
#include "target_internal.h"

#include <libopencm3/cm3/cortex.h>
#include <libopencm3/cm3/scb.h>

/* What to run SWD and JTAG at unless told otherwise, this is conservative enough for loose wires */
#define DEFAULT_FREQUENCY 4000000U

/* A crash this soon after startup is taken as the firmware being broken */
#define CRASH_LOOP_TIME_MS 10000U

#define BOOT_DELAY_MS 100U
static volatile uint32_t boot_countdown = 0U;

#define UART_LED_MS 50U
static volatile uint32_t uart_led_countdown = 0U;

static bool cmd_io_voltage(target_s *target, int argc, const char **argv);

const command_s platform_cmd_list[] = {
	{"io_voltage", cmd_io_voltage, "Display or set the voltage of the probe's IOs: [1.2|1.8|2.5|3.3]"},
	{NULL, NULL, NULL},
};

int platform_hwversion(void)
{
	return 0;
}

void platform_init(void)
{
	/* NB: The clocks, power, and all of the GPIO ports have already been set up by the boot stub on the V3F core */
	platform_max_frequency_set(DEFAULT_FREQUENCY);

	gpio_clear(TCK_PORT, TCK_PIN);
	gpio_speed(TCK_PORT, TCK_BIT, GPIO_SPEED_HIGH);
	gpio_mode(TCK_PORT, TCK_BIT, GPIO_MODE_OUTPUT);
	gpio_speed(TMS_PORT, TMS_BIT, GPIO_SPEED_HIGH);
	SWDIO_MODE_FLOAT();
	gpio_set(TDI_PORT, TDI_PIN);
	gpio_speed(TDI_PORT, TDI_BIT, GPIO_SPEED_HIGH);
	gpio_mode(TDI_PORT, TDI_BIT, GPIO_MODE_OUTPUT);
	gpio_set(TDO_PORT, TDO_PIN);
	gpio_mode(TDO_PORT, TDO_BIT, GPIO_MODE_PULL);
	platform_nrst_set_val(false);

	platform_timing_init();
	blackmagic_usb_init();
	aux_serial_init();
}

void platform_nrst_set_val(const bool assert)
{
	/* Never drive this high, only pull it up. It might be at a different voltage, or driven by something else too. */
	if (assert) {
		gpio_clear(NRST_PORT, NRST_PIN);
		gpio_mode(NRST_PORT, NRST_BIT, GPIO_MODE_OPEN_DRAIN);
	} else {
		gpio_set(NRST_PORT, NRST_PIN);
		gpio_mode(NRST_PORT, NRST_BIT, GPIO_MODE_PULL);
	}
}

bool platform_nrst_get_val(void)
{
	return gpio_get(NRST_PORT, NRST_PIN) == 0U;
}

const char *platform_target_voltage(void)
{
	/* There is no way to measure the target's voltage. What we do know is the level we're driving the pins at. */
	static char result[] = "unknown (IOs at 0.0V)";
	const uint32_t voltage = la2_shared->io_voltage;
	result[16] = (char)('0' + voltage / 10U);
	result[18] = (char)('0' + voltage % 10U);
	return result;
}

static bool cmd_io_voltage(target_s *const target, const int argc, const char **const argv)
{
	(void)target;
	if (argc > 1) {
		const char *const value = argv[1];
		uint32_t voltage = 0U;
		if (value[0] >= '0' && value[0] <= '9' && value[1] == '.' && value[2] >= '0' && value[2] <= '9' &&
			value[3] == '\0')
			voltage = (uint32_t)(value[0] - '0') * 10U + (uint32_t)(value[2] - '0');
		if (voltage != 12U && voltage != 18U && voltage != 25U && voltage != 33U) {
			gdb_out("Unsupported voltage, choose one of 1.2, 1.8, 2.5 or 3.3\n");
			return false;
		}
		la2_shared->io_voltage_request = voltage;
		/* The other core polls this every millisecond. Also give the regulator some time to settle. */
		platform_delay(20U);
	}
	const uint32_t voltage = la2_shared->io_voltage;
	gdb_outf("IO voltage: %" PRIu32 ".%" PRIu32 "V\n", voltage / 10U, voltage % 10U);
	return true;
}

void platform_status_set(const uint32_t mask, const bool state)
{
	CM_ATOMIC_CONTEXT();
	if (state)
		la2_shared->status |= mask;
	else
		la2_shared->status &= ~mask;
}

/*
 * Turn this into a pulse for each time there's activity, rather than having it on for as long as there is data in some
 * buffer: that can be forever for received data, when nothing on the host has the serial port open.
 */
void platform_uart_led(const bool state)
{
	if (state) {
		uart_led_countdown = UART_LED_MS;
		platform_status_set(LA2_STATUS_UART, true);
	}
}

void platform_heartbeat(void)
{
	++la2_shared->heartbeat;
	platform_status_set(LA2_STATUS_USB_UP, usb_get_config() != 0U);

	if (uart_led_countdown && --uart_led_countdown == 0U)
		platform_status_set(LA2_STATUS_UART, false);
	if (boot_countdown && --boot_countdown == 0U)
		platform_request_boot();
}

void platform_schedule_boot(void)
{
	boot_countdown = BOOT_DELAY_MS;
}

/* Return to the WeAct bootloader, which allows for changing the firmware in any of the application slots over USB */
void platform_request_boot(void)
{
	cm_disable_interrupts();
	LA2_BOOT_REQUEST = LA2_BOOT_IAP;
	scb_reset_system();
}

void platform_crashed(void)
{
	cm_disable_interrupts();
	/* Restart, but don't get stuck in a loop of doing just that: early on go to the bootloader instead */
	LA2_BOOT_REQUEST = platform_time_ms() < CRASH_LOOP_TIME_MS ? LA2_BOOT_IAP : 0U;
	scb_reset_system();
}

void platform_target_clk_output_enable(const bool enable)
{
	(void)enable;
}

bool platform_spi_init(const spi_bus_e bus)
{
	(void)bus;
	return false;
}

bool platform_spi_deinit(const spi_bus_e bus)
{
	(void)bus;
	return false;
}

bool platform_spi_chip_select(const uint8_t device_select)
{
	(void)device_select;
	return false;
}

uint8_t platform_spi_xfer(const spi_bus_e bus, const uint8_t value)
{
	(void)bus;
	return value;
}
