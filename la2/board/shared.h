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
 * Words shared between the two cores, and between the firmware and the WeAct bootloader. These live at the very top
 * of the shared SRAM, which is outside of what either core's linker script hands out.
 */

#ifndef PLATFORMS_WEACT_LA2_SHARED_H
#define PLATFORMS_WEACT_LA2_SHARED_H

#include <stdint.h>

/* Boot request, read by the WeAct bootloader ("IAP") after a system reset */
#define LA2_BOOT_REQUEST (*(volatile uint32_t *)0x2017fff0U)
/* Stay in the bootloader */
#define LA2_BOOT_IAP 0x69617021U
/* Make a different application slot the active one, and start it */
#define LA2_BOOT_SLOT(n)   (0x736c7400U | (n))
#define LA2_SLOT_COUNT     3U
/* Where the slots are in the Flash, at the addresses it runs from */
#define LA2_SLOTS_START    0x00006000U
#define LA2_SLOT_SIZE      0x0004c000U

typedef struct la2_shared {
	/* Written by the V5F: incremented every millisecond once the firmware is up, and a set of LA2_STATUS_* */
	uint32_t heartbeat;
	uint32_t status;
	/* Written by the V3F: IO voltage in 0.1V steps */
	uint32_t io_voltage;
	/* Written by the V5F to ask for a different IO voltage, and set back to 0 by the V3F when done with it */
	uint32_t io_voltage_request;
} la2_shared_s;

#define la2_shared ((volatile la2_shared_s *)0x2017ffd0U)

#define LA2_STATUS_IDLE   (1U << 0U)
#define LA2_STATUS_RUN    (1U << 1U)
#define LA2_STATUS_ERROR  (1U << 2U)
#define LA2_STATUS_UART   (1U << 3U)
/* A USB host has configured the probe */
#define LA2_STATUS_USB_UP (1U << 4U)

#endif /* PLATFORMS_WEACT_LA2_SHARED_H */
