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

/* Vector table for the V5F, and the glue between it and the interrupt handlers */

#include "general.h"
#include "platform.h"
#include "ch32h4.h"
#include "timing_ch32h4.h"
#include "aux_serial.h"

#include <libopencm3/cm3/scb.h>

#define INTERRUPT __attribute__((interrupt("machine")))

void USB_ISR(void);
void USBUSART_ISR(void);
void USBUSART_DMA_TX_ISR(void);
void USBUSART_DMA_RX_ISR(void);

/* Exceptions and interrupts nobody asked for: this is a bug, so start over */
static void INTERRUPT irq_unexpected(void)
{
	platform_crashed();
}

static void INTERRUPT irq_systick(void)
{
	sys_tick_handler();
}

static void INTERRUPT irq_usb(void)
{
	USB_ISR();
}

static void INTERRUPT irq_usart(void)
{
	USBUSART_ISR();
}

static void INTERRUPT irq_usart_dma_tx(void)
{
	USBUSART_DMA_TX_ISR();
}

static void INTERRUPT irq_usart_dma_rx(void)
{
	USBUSART_DMA_RX_ISR();
}

typedef void (*irq_handler_t)(void);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
#pragma GCC diagnostic ignored "-Wpedantic"
/* NB: Entry 0 is not used, the reset vector is given to the core by the V3F */
const irq_handler_t vector_table[CH32H4_IRQ_COUNT] __attribute__((aligned(1024), used)) = {
	[0U ... CH32H4_IRQ_COUNT - 1U] = irq_unexpected,
	[CH32H4_SYSTICK1_IRQ] = irq_systick,
	[USB_IRQ] = irq_usb,
	[USBUSART_IRQ] = irq_usart,
	[USBUSART_DMA_TX_IRQ] = irq_usart_dma_tx,
	[USBUSART_DMA_RX_IRQ] = irq_usart_dma_rx,
};
#pragma GCC diagnostic pop
