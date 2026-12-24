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
 * USB device interface for the CH32H417.
 *
 * Black Magic Debug's shared code is written for the USB device API of libopencm3, which does not support this part.
 * The headers in this directory are at the paths, and use the names, which that code expects. Only what it makes use of
 * is here. The implementation is in usbd.c (requests on the control endpoint) and usbhs.c (the controller).
 */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_USBD_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_USBD_H

#include <stdint.h>

/* Contents of a SETUP packet, USB 2.0 table 9-2 */
struct usb_setup_data {
	uint8_t bmRequestType;
	uint8_t bRequest;
	uint16_t wValue;
	uint16_t wIndex;
	uint16_t wLength;
};

/* Fields of bmRequestType. The direction is also part of an endpoint's address. */
#define USB_REQ_TYPE_OUT       0x00U
#define USB_REQ_TYPE_IN        0x80U
#define USB_REQ_TYPE_TYPE      0x60U
#define USB_REQ_TYPE_STANDARD  0x00U
#define USB_REQ_TYPE_CLASS     0x20U
#define USB_REQ_TYPE_VENDOR    0x40U
#define USB_REQ_TYPE_RECIPIENT 0x1fU
#define USB_REQ_TYPE_DEVICE    0x00U
#define USB_REQ_TYPE_INTERFACE 0x01U
#define USB_REQ_TYPE_ENDPOINT  0x02U

/* Descriptor types, USB 2.0 table 9-5 and the interface association ECN */
#define USB_DT_DEVICE                1U
#define USB_DT_CONFIGURATION         2U
#define USB_DT_STRING                3U
#define USB_DT_INTERFACE             4U
#define USB_DT_ENDPOINT              5U
#define USB_DT_INTERFACE_ASSOCIATION 11U

/*
 * Descriptors, USB 2.0 section 9.6. Their fields are laid out in memory the way they get sent, without needing any
 * padding. Some are followed by members that are for our own use: only the size given next to these gets sent.
 */
struct usb_device_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint16_t bcdUSB;
	uint8_t bDeviceClass;
	uint8_t bDeviceSubClass;
	uint8_t bDeviceProtocol;
	uint8_t bMaxPacketSize0;
	uint16_t idVendor;
	uint16_t idProduct;
	uint16_t bcdDevice;
	uint8_t iManufacturer;
	uint8_t iProduct;
	uint8_t iSerialNumber;
	uint8_t bNumConfigurations;
};

#define USB_DT_DEVICE_SIZE 18U

struct usb_endpoint_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bEndpointAddress;
	uint8_t bmAttributes;
	uint16_t wMaxPacketSize;
	uint8_t bInterval;
};

#define USB_DT_ENDPOINT_SIZE 7U

#define USB_ENDPOINT_ATTR_BULK      2U
#define USB_ENDPOINT_ATTR_INTERRUPT 3U

struct usb_interface_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bInterfaceNumber;
	uint8_t bAlternateSetting;
	uint8_t bNumEndpoints;
	uint8_t bInterfaceClass;
	uint8_t bInterfaceSubClass;
	uint8_t bInterfaceProtocol;
	uint8_t iInterface;

	/* Array of bNumEndpoints entries */
	const struct usb_endpoint_descriptor *endpoint;
	/* Class specific descriptors, these go in between the interface's and its endpoints' */
	const void *extra;
	uint16_t extralen;
};

#define USB_DT_INTERFACE_SIZE 9U

struct usb_iface_assoc_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bFirstInterface;
	uint8_t bInterfaceCount;
	uint8_t bFunctionClass;
	uint8_t bFunctionSubClass;
	uint8_t bFunctionProtocol;
	uint8_t iFunction;
};

#define USB_DT_INTERFACE_ASSOCIATION_SIZE 8U

struct usb_interface {
	/* This has to be 1, there is no support for alternate settings */
	uint8_t num_altsetting;
	/* Only for the first interface of a function */
	const struct usb_iface_assoc_descriptor *iface_assoc;
	const struct usb_interface_descriptor *altsetting;
};

struct usb_config_descriptor {
	uint8_t bLength;
	uint8_t bDescriptorType;
	/* Filled in when sending this */
	uint16_t wTotalLength;
	uint8_t bNumInterfaces;
	uint8_t bConfigurationValue;
	uint8_t iConfiguration;
	uint8_t bmAttributes;
	uint8_t bMaxPower;

	/* Array of bNumInterfaces entries */
	const struct usb_interface *interface;
};

#define USB_DT_CONFIGURATION_SIZE 9U

typedef struct usbd_device usbd_device;
typedef struct usbd_driver usbd_driver;

enum usbd_request_return_codes {
	/* Refuse the request, which stalls the control endpoint */
	USBD_REQ_NOTSUPP,
	USBD_REQ_HANDLED,
	/* The request is for somebody else */
	USBD_REQ_NEXT_CALLBACK,
};

/* Runs once the host has seen the request succeed */
typedef void (*usbd_control_complete_callback)(usbd_device *dev, struct usb_setup_data *req);
/*
 * Handles a control request. When this gets called, buf points to the data that came with the request, or to where to
 * put the reply. len has the amount of data received, or the maximum for the reply: reduce it to send less than that.
 */
typedef enum usbd_request_return_codes (*usbd_control_callback)(usbd_device *dev, struct usb_setup_data *req,
	uint8_t **buf, uint16_t *len, usbd_control_complete_callback *complete);
/* The host selected a configuration, or none if value is 0. This has to set up the endpoints and control callbacks. */
typedef void (*usbd_set_config_callback)(usbd_device *dev, uint16_t value);
/* A packet was received, or picked up by the host */
typedef void (*usbd_endpoint_callback)(usbd_device *dev, uint8_t ep);

/* There is only one USB device: calling this again starts over with the same one. The strings are ASCII. */
usbd_device *usbd_init(const usbd_driver *driver, const struct usb_device_descriptor *device_descriptor,
	const struct usb_config_descriptor *config_descriptor, const char *const *strings, int string_count,
	uint8_t *control_buffer, uint16_t control_buffer_size);
/* To be called on every interrupt of the controller */
void usbd_poll(usbd_device *dev);

/*
 * Have callback called for the requests whose bmRequestType, masked by type_mask, equals type. These registrations are
 * dropped when the host selects a configuration. Returns 0 on success, or -1 if there is no more room.
 */
int usbd_register_control_callback(usbd_device *dev, uint8_t type, uint8_t type_mask, usbd_control_callback callback);
/* Returns 0 on success, or -1 if there is no more room */
int usbd_register_set_config_callback(usbd_device *dev, usbd_set_config_callback callback);

/* Bit 7 of the address gives the direction of the endpoint, see USB_REQ_TYPE_IN. The callback may be NULL. */
void usbd_ep_setup(usbd_device *dev, uint8_t addr, uint8_t type, uint16_t max_size, usbd_endpoint_callback callback);
/* Returns the number of bytes accepted. That is 0 for as long as the host has not picked up the previous packet. */
uint16_t usbd_ep_write_packet(usbd_device *dev, uint8_t addr, const void *buf, uint16_t len);
/* Returns the number of bytes read. Whatever there is beyond len bytes in the packet is lost. */
uint16_t usbd_ep_read_packet(usbd_device *dev, uint8_t addr, void *buf, uint16_t len);
/* Have an OUT endpoint refuse packets for the time being, or accept them again */
void usbd_ep_nak_set(usbd_device *dev, uint8_t addr, uint8_t nak);

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_USBD_H */
