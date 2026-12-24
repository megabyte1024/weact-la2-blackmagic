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

/* USB Device Firmware Upgrade class 1.1: the parts needed for telling the host that we can go to a bootloader */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_DFU_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_DFU_H

#include <stdint.h>

/* Functional descriptor, section 4.1.3 */
#define DFU_FUNCTIONAL       0x21U
#define USB_DFU_CAN_DOWNLOAD (1U << 0U)
#define USB_DFU_WILL_DETACH  (1U << 3U)

struct usb_dfu_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bmAttributes;
	uint16_t wDetachTimeout;
	uint16_t wTransferSize;
	uint16_t bcdDFUVersion;
} __attribute__((packed));

/* Requests, table 3.2 */
#define DFU_DETACH    0U
#define DFU_GETSTATUS 3U

/* Contents of the reply to DFU_GETSTATUS, section 6.1.2 */
#define DFU_STATUS_OK 0U

enum dfu_state {
	STATE_APP_IDLE,
};

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_DFU_H */
