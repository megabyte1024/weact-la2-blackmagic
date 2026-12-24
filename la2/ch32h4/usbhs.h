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

/* The CH32H417's USB 2.0 High Speed device controller, and how it interacts with the handling of control requests */

#ifndef PLATFORMS_COMMON_CH32H4_USBHS_H
#define PLATFORMS_COMMON_CH32H4_USBHS_H

#include <stdint.h>
#include <stdbool.h>
#include <libopencm3/usb/usbd.h>

/* The shared code selects a controller by way of this. There is only one we know of, so it has nothing to tell. */
struct usbd_driver {
	uint8_t unused;
};

extern const usbd_driver ch32h4_usbhs_driver;

/* High Speed doesn't allow for any other size */
#define USBHS_EP0_SIZE 64U

/* Provided by the controller (usbhs.c), on top of the usbd_ep_*() functions which work on all endpoints but 0 */
void usbhs_init(void);
void usbhs_set_address(uint8_t address);
/* Turns off all endpoints but 0 */
void usbhs_ep_disable_all(void);
bool usbhs_ep_enabled(uint8_t addr);
bool usbhs_ep_halted(uint8_t addr);
/* Clearing the halt condition is valid without it being set too, and always resets the data toggle */
void usbhs_ep_set_halted(usbd_device *dev, uint8_t addr, bool halted);
/* Endpoint 0 is idle after a SETUP packet. These say what to do about the next packet, and only about that one. */
void usbhs_ep0_send(const void *data, uint16_t len);
void usbhs_ep0_receive(void);
void usbhs_ep0_stall(void);

/* Provided by the handling of control requests (usbd.c), called from usbd_poll() */
void usbd_handle_bus_reset(usbd_device *dev);
void usbd_handle_setup(usbd_device *dev, const struct usb_setup_data *request);
/* The packet from usbhs_ep0_send() was picked up by the host */
void usbd_handle_ep0_sent(usbd_device *dev);
/* A packet arrived after usbhs_ep0_receive() */
void usbd_handle_ep0_received(usbd_device *dev, const uint8_t *data, uint16_t len);

#endif /* PLATFORMS_COMMON_CH32H4_USBHS_H */
