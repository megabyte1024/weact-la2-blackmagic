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

/* USB Binary device Object Store, USB 3.2 section 9.6.2. The only capabilities supported are platform specific ones. */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_BOS_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_BOS_H

#include <stdint.h>
#include <libopencm3/usb/usbd.h>

#define USB_DT_BOS               15U
#define USB_DT_DEVICE_CAPABILITY 16U

/* Device capability types */
#define USB_DCT_PLATFORM 5U

typedef struct usb_bos_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	/* Filled in when sending this */
	uint16_t wTotalLength;
	uint8_t bNumDeviceCaps;

	/* Array of bNumDeviceCaps entries of type usb_platform_device_capability_descriptor */
	const void *device_capability_descriptors;
} usb_bos_descriptor;

#define USB_DT_BOS_SIZE 5U

/* The first three fields are little endian numbers. All others are bytes in the order in which a UUID is written. */
typedef struct usb_bos_uuid {
	uint32_t time_low;
	uint16_t time_mid;
	uint16_t time_high_and_version;
	uint8_t clock_sequence_and_node[8];
} usb_bos_uuid;

typedef struct usb_device_capability_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDevCapabilityType;
} usb_device_capability_descriptor;

typedef struct usb_platform_device_capability_descriptor {
	/* The length in here includes that of the capability data */
	usb_device_capability_descriptor device_capability_descriptor;
	uint8_t bReserved;
	usb_bos_uuid PlatformCapabilityUUID;

	/* Sent right after the above */
	const void *CapabilityData;
} usb_platform_device_capability_descriptor;

#define USB_DCT_PLATFORM_SIZE 20U

void usbd_register_bos_descriptor(usbd_device *dev, const usb_bos_descriptor *bos);

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_BOS_H */
