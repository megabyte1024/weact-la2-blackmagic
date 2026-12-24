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

/* This file provides the platform specific declarations for the WeAct Studio Logic Analyzer V2. */

#ifndef PLATFORMS_WEACT_LA2_PLATFORM_H
#define PLATFORMS_WEACT_LA2_PLATFORM_H

#include "ch32h4.h"
#include "gpio.h"
#include "shared.h"
#include "timing.h"
#include "timing_ch32h4.h"
#include "usbhs.h"

#define PLATFORM_HAS_CUSTOM_COMMANDS

#if ENABLE_DEBUG == 1
#define PLATFORM_HAS_DEBUG
extern bool debug_bmp;
#endif

#define PLATFORM_IDENT "(WeAct LA2) "

/*
 * Pin assignment, using the names printed on the board:
 *
 * D2 = PD12: UART RX (from the target)
 * D3 = PD13: UART TX (to the target)
 * D4 = PD14: TDO
 * D5 = PD15: TDI
 * D6 = PF0:  SWCLK/TCK
 * D7 = PF1:  nRST
 * D8 = PF2:  SWDIO/TMS
 *
 * D2, D3 and D6 to D8 are the same as in the board's stock USB to UART and CMSIS-DAP firmware.
 */
#define TDI_PORT GPIOD
#define TDI_BIT  15U
#define TDI_PIN  GPIO_PIN(TDI_BIT)
#define TDO_PORT GPIOD
#define TDO_BIT  14U
#define TDO_PIN  GPIO_PIN(TDO_BIT)
#define TCK_PORT GPIOF
#define TCK_BIT  0U
#define TCK_PIN  GPIO_PIN(TCK_BIT)
#define TMS_PORT GPIOF
#define TMS_BIT  2U
#define TMS_PIN  GPIO_PIN(TMS_BIT)

#define SWCLK_PORT TCK_PORT
#define SWCLK_PIN  TCK_PIN
#define SWDIO_PORT TMS_PORT
#define SWDIO_PIN  TMS_PIN

#define NRST_PORT GPIOF
#define NRST_BIT  1U
#define NRST_PIN  GPIO_PIN(NRST_BIT)

#define TMS_SET_MODE() gpio_mode(TMS_PORT, TMS_BIT, GPIO_MODE_OUTPUT)

#define SWDIO_MODE_DRIVE() gpio_mode(SWDIO_PORT, TMS_BIT, GPIO_MODE_OUTPUT)
/* The output bit defines which way an input is pulled. SWDIO needs a pull-up, and the board doesn't have one. */
#define SWDIO_MODE_FLOAT()                                    \
	do {                                                      \
		gpio_mode(SWDIO_PORT, TMS_BIT, GPIO_MODE_FLOAT);      \
		gpio_set(SWDIO_PORT, SWDIO_PIN);                      \
		gpio_mode(SWDIO_PORT, TMS_BIT, GPIO_MODE_PULL);       \
	} while (0)

#define USBUSART             USART1
#define USBUSART_IRQ         CH32H4_USART1_IRQ
#define USBUSART_ISR(x)      usart1_isr(x)
#define USBUSART_PORT        GPIOD
#define USBUSART_RX_BIT      12U
#define USBUSART_TX_BIT      13U
#define USBUSART_DMA_TX_CHAN 2U
#define USBUSART_DMA_TX_REQ  DMAMUX_REQ_USART1_TX
#define USBUSART_DMA_TX_IRQ  CH32H4_DMA1_CH2_IRQ
#define USBUSART_DMA_TX_ISR(x) dma1_channel2_isr(x)
#define USBUSART_DMA_RX_CHAN 3U
#define USBUSART_DMA_RX_REQ  DMAMUX_REQ_USART1_RX
#define USBUSART_DMA_RX_IRQ  CH32H4_DMA1_CH3_IRQ
#define USBUSART_DMA_RX_ISR(x) dma1_channel3_isr(x)

/* USART1 is alternate function 14 on both PD12 and PD13, which share a register */
#define UART_PIN_SETUP()                                                       \
	do {                                                                       \
		AFIO_AFR(3U, USBUSART_RX_BIT) =                                        \
			(AFIO_AFR(3U, USBUSART_RX_BIT) & ~0x00ff0000U) | 0x00ee0000U;      \
		gpio_set(USBUSART_PORT, GPIO_PIN(USBUSART_RX_BIT));                    \
		gpio_mode(USBUSART_PORT, USBUSART_RX_BIT, GPIO_MODE_PULL);             \
		gpio_speed(USBUSART_PORT, USBUSART_TX_BIT, GPIO_SPEED_HIGH);           \
		gpio_mode(USBUSART_PORT, USBUSART_TX_BIT, GPIO_MODE_AF);               \
	} while (0)

/* Selecting this baud rate starts the board's bootloader, as it does with the vendor's applications */
#define BOOTLOADER_BAUD_RATE 2048U

#define USB_DRIVER       ch32h4_usbhs_driver
#define USB_IRQ          CH32H4_USBHS_IRQ
#define USB_ISR(x)       usbhs_isr(x)
#define USB_MAX_INTERVAL 11
#define USB_HS

/* Interrupts do not nest on this platform, so there's nothing gained from having priorities */
#define IRQ_PRI_USB 0U

/*
 * Bit-banging speeds, given in V5F clock cycles per bit. The first two are too fast for a simple logic analyzer, and come
 * from timing SWD reads on the V5F itself. See platform_max_frequency_set().
 */
#define BITBANG_NO_DELAY_CYCLES 13U
#define BITBANG_0_DELAY_CYCLES  27U
/*
 * Measured with a logic analyzer. Most dividers have an offset of 35 cycles, but with some of them the delay loops run
 * faster and it is only 22. Use the latter, so that the clock is never faster than what was asked for.
 */
#define BITBANG_DIVIDER_OFFSET  22U
#define BITBANG_DIVIDER_FACTOR  14U

/* The LED belongs to the other core, which decides how to show these */
void platform_status_set(uint32_t mask, bool state);
void platform_uart_led(bool state);
/* Called every millisecond, to tell the other core that we're alive */
void platform_heartbeat(void);
/* Go to the bootloader in a moment, once the ongoing USB transfer had the time to complete */
void platform_schedule_boot(void);
/* Something went badly wrong, reboot */
void platform_crashed(void) __attribute__((noreturn));

#define SET_RUN_STATE(state)                              \
	{                                                     \
		running_status = (state);                         \
		platform_status_set(LA2_STATUS_RUN, (state)); \
	}
#define SET_IDLE_STATE(state)  platform_status_set(LA2_STATUS_IDLE, (state))
#define SET_ERROR_STATE(state) platform_status_set(LA2_STATUS_ERROR, (state))

#endif /* PLATFORMS_WEACT_LA2_PLATFORM_H */
