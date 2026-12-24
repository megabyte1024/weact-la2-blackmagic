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
 * Driver for the CH32H417's USB 2.0 High Speed device controller. This deals with packets, and leaves it to usbd.c to
 * make sense of the ones on endpoint 0.
 */

#include <string.h>

#include "general.h"
#include "ch32h4.h"
#include "usbhs.h"

#define USBHSD_BASE 0x40030000U

#define USBHSD_CONTROL     MMIO8(USBHSD_BASE + 0x00U)
#define USBHSD_BASE_MODE   MMIO8(USBHSD_BASE + 0x01U)
#define USBHSD_INT_EN      MMIO8(USBHSD_BASE + 0x02U)
#define USBHSD_DEV_AD      MMIO8(USBHSD_BASE + 0x03U)
#define USBHSD_INT_FG      MMIO8(USBHSD_BASE + 0x08U)
#define USBHSD_INT_ST      MMIO8(USBHSD_BASE + 0x09U)
#define USBHSD_TX_EN       MMIO16(USBHSD_BASE + 0x10U)
#define USBHSD_RX_EN       MMIO16(USBHSD_BASE + 0x12U)
#define USBHSD_TX_TOG_AUTO MMIO16(USBHSD_BASE + 0x14U)
#define USBHSD_RX_TOG_AUTO MMIO16(USBHSD_BASE + 0x16U)
/* Endpoint 0 has a single buffer for both directions */
#define USBHSD_EP0_DMA     MMIO32(USBHSD_BASE + 0x20U)
#define USBHSD_RX_DMA(ep)  MMIO32(USBHSD_BASE + 0x20U + ((ep)*4U))
#define USBHSD_TX_DMA(ep)  MMIO32(USBHSD_BASE + 0x3cU + ((ep)*4U))
#define USBHSD_MAX_LEN(ep) MMIO32(USBHSD_BASE + 0x5cU + ((ep)*4U))
#define USBHSD_RX_LEN(ep)  MMIO16(USBHSD_BASE + 0x7cU + ((ep)*4U))
#define USBHSD_TX_LEN(ep)  MMIO16(USBHSD_BASE + 0x9cU + ((ep)*4U))
#define USBHSD_TX_CTRL(ep) MMIO8(USBHSD_BASE + 0x9eU + ((ep)*4U))
#define USBHSD_RX_CTRL(ep) MMIO8(USBHSD_BASE + 0x9fU + ((ep)*4U))

#define USBHSD_CONTROL_RST_LINK     (1U << 0U)
#define USBHSD_CONTROL_PHY_SUSPENDM (1U << 3U)
#define USBHSD_CONTROL_DMA_EN       (1U << 4U)
#define USBHSD_CONTROL_DEV_EN       (1U << 5U)

#define USBHSD_BASE_MODE_HIGH_SPEED 1U

/* These are the same for INT_EN and INT_FG */
#define USBHSD_INT_BUS_RESET (1U << 0U)
#define USBHSD_INT_TRANSFER  (1U << 4U)

#define USBHSD_INT_ST_IN      (1U << 4U)
#define USBHSD_INT_ST_EP_MASK 7U

/* Bits common to both of the control registers of an endpoint */
#define USBHSD_CTRL_NAK      0U
#define USBHSD_CTRL_STALL    1U
#define USBHSD_CTRL_ACK      2U
#define USBHSD_CTRL_RES_MASK 3U
#define USBHSD_CTRL_DATA1    (1U << 2U)
#define USBHSD_CTRL_TOG_MASK (3U << 2U)
#define USBHSD_CTRL_DONE     (1U << 7U)
/* Only found on the receiving side. The first one is only valid for endpoint 0, the second for all others. */
#define USBHSD_CTRL_IS_SETUP  (1U << 3U)
#define USBHSD_CTRL_TOG_MATCH (1U << 4U)

#define USBHSD_ENDPOINTS 8U
#define USBHSD_EP_SIZE   512U

/*
 * Buffers the controller does DMA on. Endpoint 0 has a single one for both directions. The maximum packet length
 * configured for an endpoint limits how much gets written on reception.
 */
static uint8_t ep0_buffer[USBHS_EP0_SIZE] __attribute__((aligned(4)));
static uint8_t in_buffer[USBHSD_ENDPOINTS - 1U][USBHSD_EP_SIZE] __attribute__((aligned(4)));
static uint8_t out_buffer[USBHSD_ENDPOINTS - 1U][USBHSD_EP_SIZE] __attribute__((aligned(4)));

/* The controller takes care of the data toggles, except for endpoint 0. These are for the next packet. */
static uint8_t ep0_in_toggle;
static uint8_t ep0_out_toggle;

typedef struct endpoint {
	usbd_endpoint_callback in_callback;
	usbd_endpoint_callback out_callback;
	/* There's a packet the host didn't pick up yet */
	volatile bool in_pending;
	/* Don't accept any more packets for the time being */
	volatile bool out_paused;
	/* Length of the packet the callback is being called for */
	uint16_t out_length;
} endpoint_s;

static endpoint_s endpoints[USBHSD_ENDPOINTS];

/* There is nothing in here to be used: usbd_init() just needs to be given something */
const usbd_driver ch32h4_usbhs_driver = {0U};

void usbhs_init(void)
{
	/* The PHY and the controller are clocked by their own 480MHz PLL, which runs from the 25MHz crystal */
	RCC_CTLR &= ~RCC_CTLR_USBHSPLLON;
	RCC_PLLCFGR2 &= ~(RCC_PLLCFGR2_USBHS_SRC_MASK | RCC_PLLCFGR2_USBHS_REF_MASK | RCC_PLLCFGR2_USBHS_INDIV_MASK);
	RCC_CTLR |= RCC_CTLR_USBHSPLLON;
	while (!(RCC_CTLR & RCC_CTLR_USBHSPLLRDY))
		continue;
	RCC_CFGR0 |= RCC_CFGR0_UTMION;
	RCC_HBPCENR |= RCC_HB_USBHS;

	USBHSD_CONTROL = USBHSD_CONTROL_RST_LINK | USBHSD_CONTROL_PHY_SUSPENDM;
	USBHSD_INT_EN = USBHSD_INT_BUS_RESET | USBHSD_INT_TRANSFER;
	USBHSD_TX_TOG_AUTO = 0U;
	USBHSD_RX_TOG_AUTO = 0U;
	USBHSD_EP0_DMA = (uint32_t)ep0_buffer;
	USBHSD_MAX_LEN(0U) = USBHS_EP0_SIZE;
	usbhs_ep_disable_all();
	USBHSD_BASE_MODE = USBHSD_BASE_MODE_HIGH_SPEED;
	/* This attaches us to the bus, which the host reacts to with a reset */
	USBHSD_CONTROL = USBHSD_CONTROL_DEV_EN | USBHSD_CONTROL_DMA_EN | USBHSD_CONTROL_PHY_SUSPENDM;
}

void usbhs_set_address(const uint8_t address)
{
	USBHSD_DEV_AD = address;
}

/* All data must have made it to memory before the controller gets told that it can have it */
static void usbhs_data_barrier(void)
{
	__asm__ volatile("fence" : : : "memory");
}

/* Endpoint 0 */

void usbhs_ep0_send(const void *const data, const uint16_t len)
{
	if (len)
		memcpy(ep0_buffer, data, len);
	usbhs_data_barrier();
	USBHSD_TX_LEN(0U) = len;
	USBHSD_TX_CTRL(0U) = ep0_in_toggle | USBHSD_CTRL_ACK;
	ep0_in_toggle ^= USBHSD_CTRL_DATA1;
}

void usbhs_ep0_receive(void)
{
	USBHSD_RX_CTRL(0U) = ep0_out_toggle | USBHSD_CTRL_ACK;
	ep0_out_toggle ^= USBHSD_CTRL_DATA1;
}

void usbhs_ep0_stall(void)
{
	/* SETUP packets are always accepted, and end this */
	USBHSD_TX_CTRL(0U) = USBHSD_CTRL_DATA1 | USBHSD_CTRL_STALL;
	USBHSD_RX_CTRL(0U) = USBHSD_CTRL_DATA1 | USBHSD_CTRL_STALL;
}

static void usbhs_ep0_idle(void)
{
	USBHSD_TX_CTRL(0U) = USBHSD_CTRL_DATA1 | USBHSD_CTRL_NAK;
	USBHSD_RX_CTRL(0U) = USBHSD_CTRL_DATA1 | USBHSD_CTRL_NAK;
}

static void usbhs_handle_ep0_out(usbd_device *const dev, const uint8_t ctrl)
{
	/* Also drops any packet still waiting to be sent, which belongs to a transfer the host gave up on */
	usbhs_ep0_idle();
	if (ctrl & USBHSD_CTRL_IS_SETUP) {
		struct usb_setup_data request;
		memcpy(&request, ep0_buffer, sizeof(request));
		/* What follows a SETUP packet starts from DATA1, for either direction */
		ep0_in_toggle = USBHSD_CTRL_DATA1;
		ep0_out_toggle = USBHSD_CTRL_DATA1;
		usbd_handle_setup(dev, &request);
	} else
		usbd_handle_ep0_received(dev, ep0_buffer, USBHSD_RX_LEN(0U));
}

/* All other endpoints */

static bool usbhs_is_in(const uint8_t addr)
{
	return (addr & USB_REQ_TYPE_IN) != 0U;
}

static uint8_t usbhs_ep_number(const uint8_t addr)
{
	return addr & 0x0fU;
}

/*
 * Change how to respond to the host. An endpoint the host has halted stays that way: usbhs_ep_set_halted() picks the
 * right response once the host clears that condition.
 */
static void usbhs_in_respond(const uint8_t ep, const uint8_t response)
{
	const uint8_t ctrl = USBHSD_TX_CTRL(ep);
	if ((ctrl & USBHSD_CTRL_RES_MASK) != USBHSD_CTRL_STALL)
		USBHSD_TX_CTRL(ep) = (ctrl & USBHSD_CTRL_TOG_MASK) | response;
}

static void usbhs_out_respond(const uint8_t ep, const uint8_t response)
{
	const uint8_t ctrl = USBHSD_RX_CTRL(ep);
	if ((ctrl & USBHSD_CTRL_RES_MASK) != USBHSD_CTRL_STALL)
		USBHSD_RX_CTRL(ep) = (ctrl & USBHSD_CTRL_TOG_MASK) | response;
}

void usbd_ep_setup(usbd_device *const dev, const uint8_t addr, const uint8_t type, const uint16_t max_size,
	const usbd_endpoint_callback callback)
{
	(void)dev;
	/* The controller makes no difference between bulk and interrupt endpoints, and we don't do isochronous ones */
	(void)type;
	const uint8_t ep = usbhs_ep_number(addr);
	const uint16_t bit = 1U << ep;
	if (usbhs_is_in(addr)) {
		endpoints[ep].in_callback = callback;
		endpoints[ep].in_pending = false;
		USBHSD_TX_DMA(ep) = (uint32_t)in_buffer[ep - 1U];
		USBHSD_TX_CTRL(ep) = USBHSD_CTRL_NAK;
		USBHSD_TX_TOG_AUTO |= bit;
		USBHSD_TX_EN |= bit;
	} else {
		endpoints[ep].out_callback = callback;
		endpoints[ep].out_paused = false;
		USBHSD_RX_DMA(ep) = (uint32_t)out_buffer[ep - 1U];
		USBHSD_MAX_LEN(ep) = max_size;
		USBHSD_RX_CTRL(ep) = USBHSD_CTRL_ACK;
		USBHSD_RX_TOG_AUTO |= bit;
		USBHSD_RX_EN |= bit;
	}
}

void usbhs_ep_disable_all(void)
{
	/* This also gets rid of packets in either direction which are not dealt with yet */
	for (uint8_t ep = 1U; ep < USBHSD_ENDPOINTS; ++ep) {
		endpoints[ep].in_pending = false;
		USBHSD_TX_CTRL(ep) = USBHSD_CTRL_NAK;
		USBHSD_RX_CTRL(ep) = USBHSD_CTRL_NAK;
	}
	USBHSD_TX_EN = 1U;
	USBHSD_RX_EN = 1U;
}

bool usbhs_ep_enabled(const uint8_t addr)
{
	return (((usbhs_is_in(addr) ? USBHSD_TX_EN : USBHSD_RX_EN) >> usbhs_ep_number(addr)) & 1U) != 0U;
}

bool usbhs_ep_halted(const uint8_t addr)
{
	const uint8_t ep = usbhs_ep_number(addr);
	return ((usbhs_is_in(addr) ? USBHSD_TX_CTRL(ep) : USBHSD_RX_CTRL(ep)) & USBHSD_CTRL_RES_MASK) == USBHSD_CTRL_STALL;
}

void usbd_ep_nak_set(usbd_device *const dev, const uint8_t addr, const uint8_t nak)
{
	(void)dev;
	const uint8_t ep = usbhs_ep_number(addr);
	endpoints[ep].out_paused = nak != 0U;
	usbhs_out_respond(ep, nak ? USBHSD_CTRL_NAK : USBHSD_CTRL_ACK);
}

uint16_t usbd_ep_write_packet(usbd_device *const dev, const uint8_t addr, const void *const buf, const uint16_t len)
{
	(void)dev;
	const uint8_t ep = usbhs_ep_number(addr);
	if (len > USBHSD_EP_SIZE || endpoints[ep].in_pending)
		return 0U;

	memcpy(in_buffer[ep - 1U], buf, len);
	usbhs_data_barrier();
	USBHSD_TX_LEN(ep) = len;
	endpoints[ep].in_pending = true;
	usbhs_in_respond(ep, USBHSD_CTRL_ACK);
	return len;
}

uint16_t usbd_ep_read_packet(usbd_device *const dev, const uint8_t addr, void *const buf, const uint16_t len)
{
	(void)dev;
	const uint8_t ep = usbhs_ep_number(addr);
	const uint16_t count = MIN(len, endpoints[ep].out_length);
	endpoints[ep].out_length = 0U;
	memcpy(buf, out_buffer[ep - 1U], count);
	return count;
}

static void usbhs_handle_in(usbd_device *const dev, const uint8_t ep)
{
	/* This also is what clears the done bit */
	usbhs_in_respond(ep, USBHSD_CTRL_NAK);
	endpoints[ep].in_pending = false;
	if (endpoints[ep].in_callback)
		endpoints[ep].in_callback(dev, ep);
}

static void usbhs_handle_out(usbd_device *const dev, const uint8_t ep, const uint8_t ctrl)
{
	usbhs_out_respond(ep, USBHSD_CTRL_NAK);
	/* With the wrong toggle this is a packet we already have, sent again as the host didn't get our ACK for it */
	if (ctrl & USBHSD_CTRL_TOG_MATCH) {
		endpoints[ep].out_length = USBHSD_RX_LEN(ep);
		if (endpoints[ep].out_callback)
			endpoints[ep].out_callback(dev, ep);
	}
	/* The callback may have found that it has no room for another packet */
	if (!endpoints[ep].out_paused)
		usbhs_out_respond(ep, USBHSD_CTRL_ACK);
}

void usbhs_ep_set_halted(usbd_device *const dev, const uint8_t addr, const bool halted)
{
	const uint8_t ep = usbhs_ep_number(addr);
	if (ep == 0U)
		return;
	/*
	 * This writes a new state no matter what the current one is, with the data toggle going back to DATA0. So first
	 * take care of a packet that made it through but wasn't looked at yet, or else that would be forgotten about.
	 */
	if (usbhs_is_in(addr)) {
		if (USBHSD_TX_CTRL(ep) & USBHSD_CTRL_DONE)
			usbhs_handle_in(dev, ep);
		const uint8_t response = endpoints[ep].in_pending ? USBHSD_CTRL_ACK : USBHSD_CTRL_NAK;
		USBHSD_TX_CTRL(ep) = halted ? USBHSD_CTRL_STALL : response;
	} else {
		if (USBHSD_RX_CTRL(ep) & USBHSD_CTRL_DONE)
			usbhs_handle_out(dev, ep, USBHSD_RX_CTRL(ep));
		const uint8_t response = endpoints[ep].out_paused ? USBHSD_CTRL_NAK : USBHSD_CTRL_ACK;
		USBHSD_RX_CTRL(ep) = halted ? USBHSD_CTRL_STALL : response;
	}
}

void usbd_poll(usbd_device *const dev)
{
	const uint8_t flags = USBHSD_INT_FG;
	if (flags & USBHSD_INT_BUS_RESET) {
		USBHSD_INT_FG = USBHSD_INT_BUS_RESET;
		usbhs_ep_disable_all();
		usbhs_ep0_idle();
		usbhs_set_address(0U);
		usbd_handle_bus_reset(dev);
		return;
	}
	if (!(flags & USBHSD_INT_TRANSFER))
		return;

	/* There may be more than one endpoint to look after. The flag stays set until all of the done bits are cleared. */
	const uint8_t status = USBHSD_INT_ST;
	const uint8_t ep = status & USBHSD_INT_ST_EP_MASK;
	const uint8_t ctrl = (status & USBHSD_INT_ST_IN) ? USBHSD_TX_CTRL(ep) : USBHSD_RX_CTRL(ep);
	if (!(ctrl & USBHSD_CTRL_DONE))
		return;
	if (status & USBHSD_INT_ST_IN) {
		if (ep)
			usbhs_handle_in(dev, ep);
		else {
			/* This is followed by either more of the same, or a status packet in the other direction */
			USBHSD_TX_CTRL(0U) = ep0_in_toggle | USBHSD_CTRL_NAK;
			usbd_handle_ep0_sent(dev);
		}
	} else if (ep)
		usbhs_handle_out(dev, ep, ctrl);
	else
		usbhs_handle_ep0_out(dev, ctrl);
}
