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

/* USB Communications Device Class: the parts of CDC 1.2 and of its PSTN subclass which make up a serial port */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_CDC_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_CDC_H

#include <stdint.h>

/* CDC 1.2 tables 2, 4, 5 and 6 */
#define USB_CLASS_CDC         0x02U
#define USB_CLASS_DATA        0x0aU
#define USB_CDC_SUBCLASS_ACM  0x02U
#define USB_CDC_PROTOCOL_NONE 0x00U

/* Functional descriptors: CDC 1.2 tables 12, 13, 15 and 16, and PSTN 1.2 tables 3 and 4 */
#define CS_INTERFACE                 0x24U
#define USB_CDC_TYPE_HEADER          0x00U
#define USB_CDC_TYPE_CALL_MANAGEMENT 0x01U
#define USB_CDC_TYPE_ACM             0x02U
#define USB_CDC_TYPE_UNION           0x06U

struct usb_cdc_header_descriptor {
	uint8_t bFunctionLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint16_t bcdCDC;
} __attribute__((packed));

struct usb_cdc_call_management_descriptor {
	uint8_t bFunctionLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bmCapabilities;
	uint8_t bDataInterface;
};

struct usb_cdc_acm_descriptor {
	uint8_t bFunctionLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bmCapabilities;
};

struct usb_cdc_union_descriptor {
	uint8_t bFunctionLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bControlInterface;
	uint8_t bSubordinateInterface0;
};

/* Requests, PSTN 1.2 table 13 */
#define USB_CDC_REQ_SET_LINE_CODING        0x20U
#define USB_CDC_REQ_GET_LINE_CODING        0x21U
#define USB_CDC_REQ_SET_CONTROL_LINE_STATE 0x22U

/* PSTN 1.2 table 17. This gets used in place in a buffer of bytes, so it must not require any alignment. */
struct usb_cdc_line_coding {
	uint32_t dwDTERate;
	uint8_t bCharFormat;
	uint8_t bParityType;
	uint8_t bDataBits;
} __attribute__((packed));

/* Values for bCharFormat */
#define USB_CDC_1_STOP_BITS   0U
#define USB_CDC_1_5_STOP_BITS 1U
#define USB_CDC_2_STOP_BITS   2U

/* Values for bParityType */
#define USB_CDC_NO_PARITY   0U
#define USB_CDC_ODD_PARITY  1U
#define USB_CDC_EVEN_PARITY 2U

/* Notifications: CDC 1.2 table 19, and PSTN 1.2 table 30. Used in place too. */
#define USB_CDC_NOTIFY_SERIAL_STATE 0x20U

struct usb_cdc_notification {
	uint8_t bmRequestType;
	uint8_t bNotification;
	uint16_t wValue;
	uint16_t wIndex;
	uint16_t wLength;
} __attribute__((packed));

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_CDC_H */
