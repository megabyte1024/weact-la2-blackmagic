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

/* This is the UART side of the debug serial interface for the CH32H417, using DMA for both directions */

#include "general.h"
#include "platform.h"
#include "usb_serial.h"
#include "aux_serial.h"
#include "ch32h4.h"

#include <libopencm3/cm3/nvic.h>

/* Double buffered transmission: one gets filled from USB while the other one is being sent */
static char transmit_buffer[2U][AUX_UART_BUFFER_SIZE];
static uint8_t transmit_buffer_index = 0U;
static volatile size_t transmit_buffer_consumed = 0U;
static bool transmit_complete = true;

/* Circular buffer the receive DMA channel continuously writes to */
static char receive_buffer[AUX_UART_BUFFER_SIZE];
static uint32_t receive_write_index = 0U;
static uint32_t receive_read_index = 0U;

static usb_cdc_line_coding_s line_coding = {
	.dwDTERate = 115200U,
	.bCharFormat = USB_CDC_1_STOP_BITS,
	.bParityType = USB_CDC_NO_PARITY,
	.bDataBits = 8U,
};

static uint8_t led_state = 0U;

static void dma_route(const uint32_t channel, const uint32_t request)
{
	const uint32_t shift = DMAMUX_SHIFT(channel);
	DMAMUX_CFGR(channel) = (DMAMUX_CFGR(channel) & ~(0x7fU << shift)) | ((request - 1U) << shift);
}

void aux_serial_init(void)
{
	RCC_HB2PCENR |= RCC_HB2_USART1;
	RCC_HBPCENR |= RCC_HB_DMA1;

	UART_PIN_SETUP();

	/* 8n1, and have interrupts for when the line goes idle so we know to send off what was received so far */
	aux_serial_set_encoding(&line_coding);
	USART_CTLR3(USBUSART) = USART_CTLR3_DMAR | USART_CTLR3_DMAT;
	USART_CTLR1(USBUSART) |= USART_CTLR1_IDLEIE;

	dma_route(USBUSART_DMA_TX_CHAN, USBUSART_DMA_TX_REQ);
	DMA1_CFGR(USBUSART_DMA_TX_CHAN) = DMA_CFGR_TCIE | DMA_CFGR_MEM2PER | DMA_CFGR_MINC | DMA_CFGR_PRIO_HIGH;
	DMA1_PADDR(USBUSART_DMA_TX_CHAN) = USBUSART + 0x04U;

	dma_route(USBUSART_DMA_RX_CHAN, USBUSART_DMA_RX_REQ);
	DMA1_PADDR(USBUSART_DMA_RX_CHAN) = USBUSART + 0x04U;
	DMA1_MADDR(USBUSART_DMA_RX_CHAN) = (uint32_t)receive_buffer;
	DMA1_CNTR(USBUSART_DMA_RX_CHAN) = AUX_UART_BUFFER_SIZE;
	DMA1_CFGR(USBUSART_DMA_RX_CHAN) =
		DMA_CFGR_TCIE | DMA_CFGR_HTIE | DMA_CFGR_CIRC | DMA_CFGR_MINC | DMA_CFGR_PRIO_HIGH | DMA_CFGR_EN;

	nvic_enable_irq(USBUSART_IRQ);
	nvic_enable_irq(USBUSART_DMA_TX_IRQ);
	nvic_enable_irq(USBUSART_DMA_RX_IRQ);
}

void aux_serial_set_encoding(const usb_cdc_line_coding_s *const coding)
{
	/* Refuse baud rates the divider can't do (16 bits, 4 of which are the fraction), keeping the previous one */
	const uint32_t baud_rate = coding->dwDTERate;
#ifdef BOOTLOADER_BAUD_RATE
	/* This is one of those the divider can't do, so we don't lose anything by giving it a special meaning */
	if (baud_rate == BOOTLOADER_BAUD_RATE)
		platform_schedule_boot();
#endif
	if (baud_rate > CH32H4_HCLK_FREQUENCY / 65535U && baud_rate <= CH32H4_HCLK_FREQUENCY / 16U) {
		line_coding.dwDTERate = baud_rate;
		USART_BRR(USBUSART) = (CH32H4_HCLK_FREQUENCY + (baud_rate / 2U)) / baud_rate;
	}

	uint32_t ctlr1 = USART_CTLR1(USBUSART) & ~(USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS);
	line_coding.bParityType = USB_CDC_NO_PARITY;
	if (coding->bParityType == USB_CDC_ODD_PARITY || coding->bParityType == USB_CDC_EVEN_PARITY) {
		line_coding.bParityType = coding->bParityType;
		ctlr1 |= USART_CTLR1_PCE;
		if (coding->bParityType == USB_CDC_ODD_PARITY)
			ctlr1 |= USART_CTLR1_PS;
		/* The parity bit takes the place of the last data bit, so 8 data bits need 9 bit frames */
		line_coding.bDataBits = coding->bDataBits <= 7U ? 7U : 8U;
		if (line_coding.bDataBits == 8U)
			ctlr1 |= USART_CTLR1_M;
	} else
		line_coding.bDataBits = 8U;

	/* The register uses 0 for 1 stop bit, 2 for 2 of them and 3 for 1.5 */
	uint32_t stop_bits = 0U;
	line_coding.bCharFormat = USB_CDC_1_STOP_BITS;
	if (coding->bCharFormat == USB_CDC_1_5_STOP_BITS || coding->bCharFormat == USB_CDC_2_STOP_BITS) {
		line_coding.bCharFormat = coding->bCharFormat;
		stop_bits = coding->bCharFormat == USB_CDC_2_STOP_BITS ? 2U : 3U;
	}
	USART_CTLR2(USBUSART) =
		(USART_CTLR2(USBUSART) & ~USART_CTLR2_STOP_MASK) | (stop_bits << USART_CTLR2_STOP_SHIFT);
	USART_CTLR1(USBUSART) = ctlr1 | USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE;
}

void aux_serial_get_encoding(usb_cdc_line_coding_s *const coding)
{
	*coding = line_coding;
}

void aux_serial_set_led(const aux_serial_led_e led)
{
	led_state |= led;
	platform_uart_led(true);
}

void aux_serial_clear_led(const aux_serial_led_e led)
{
	led_state &= ~led;
	if (!led_state)
		platform_uart_led(false);
}

char *aux_serial_current_transmit_buffer(void)
{
	return transmit_buffer[transmit_buffer_index];
}

size_t aux_serial_transmit_buffer_fullness(void)
{
	return transmit_buffer_consumed;
}

/* Send the buffer that's been filled so far, and start filling the other one */
void aux_serial_switch_transmit_buffers(void)
{
	DMA1_CFGR(USBUSART_DMA_TX_CHAN) &= ~DMA_CFGR_EN;
	DMA1_MADDR(USBUSART_DMA_TX_CHAN) = (uint32_t)transmit_buffer[transmit_buffer_index];
	DMA1_CNTR(USBUSART_DMA_TX_CHAN) = transmit_buffer_consumed;
	__asm__ volatile("fence" ::: "memory");
	DMA1_CFGR(USBUSART_DMA_TX_CHAN) |= DMA_CFGR_EN;

	transmit_buffer_consumed = 0U;
	transmit_buffer_index ^= 1U;
}

/* NB: Everything from here on runs from interrupts, which don't nest on this platform. No locking is necessary. */
void aux_serial_send(const size_t len)
{
	transmit_buffer_consumed += len;

	if (len && transmit_complete) {
		transmit_complete = false;
		aux_serial_switch_transmit_buffers();
		aux_serial_set_led(AUX_SERIAL_LED_TX);
	}
}

void aux_serial_update_receive_buffer_fullness(void)
{
	receive_write_index = (AUX_UART_BUFFER_SIZE - DMA1_CNTR(USBUSART_DMA_RX_CHAN)) % AUX_UART_BUFFER_SIZE;
}

bool aux_serial_receive_buffer_empty(void)
{
	return receive_write_index == receive_read_index;
}

void aux_serial_drain_receive_buffer(void)
{
	receive_read_index = receive_write_index;
	aux_serial_clear_led(AUX_SERIAL_LED_RX);
}

void aux_serial_stage_receive_buffer(void)
{
	receive_read_index = debug_serial_fifo_send(receive_buffer, receive_read_index, receive_write_index);
}

void USBUSART_ISR(void)
{
	/* The idle flag gets cleared by reading the status register, followed by the data register */
	const uint32_t status = USART_STATR(USBUSART);
	(void)USART_DATAR(USBUSART);
	if (status & USART_STATR_IDLE)
		debug_serial_run();
}

void USBUSART_DMA_TX_ISR(void)
{
	DMA1_CFGR(USBUSART_DMA_TX_CHAN) &= ~DMA_CFGR_EN;
	DMA1_INTFCR = DMA1_FLAGS(USBUSART_DMA_TX_CHAN);

	/* Continue with the other buffer if something was put into it, making it available for USB again */
	if (transmit_buffer_consumed) {
		aux_serial_switch_transmit_buffers();
		usbd_ep_nak_set(usbdev, CDCACM_UART_ENDPOINT, 0);
	} else {
		aux_serial_clear_led(AUX_SERIAL_LED_TX);
		transmit_complete = true;
	}
}

void USBUSART_DMA_RX_ISR(void)
{
	DMA1_INTFCR = DMA1_FLAGS(USBUSART_DMA_RX_CHAN);
	debug_serial_run();
}
