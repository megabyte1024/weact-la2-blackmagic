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

/* Register definitions for the parts of the CH32H417 used by this platform */

#ifndef PLATFORMS_COMMON_CH32H4_CH32H4_H
#define PLATFORMS_COMMON_CH32H4_CH32H4_H

#include <stdint.h>
#include <stdbool.h>

#define MMIO8(addr)  (*(volatile uint8_t *)(addr))
#define MMIO16(addr) (*(volatile uint16_t *)(addr))
#define MMIO32(addr) (*(volatile uint32_t *)(addr))

/* Clock tree as set up by the V3F boot stub */
#define CH32H4_HSE_FREQUENCY  25000000U
#define CH32H4_V5F_FREQUENCY  287500000U
#define CH32H4_HCLK_FREQUENCY 143750000U

/* Interrupt numbers */
#define CH32H4_SYSTICK1_IRQ 13U
#define CH32H4_DMA1_CH2_IRQ 38U
#define CH32H4_DMA1_CH3_IRQ 39U
#define CH32H4_USART1_IRQ   48U
#define CH32H4_USBHS_IRQ    56U
#define CH32H4_IRQ_COUNT    150U

/* Independent watchdog */
#define IWDG_BASE     0x40003000U
#define IWDG_CTLR     MMIO32(IWDG_BASE + 0x00U)
#define IWDG_PSCR     MMIO32(IWDG_BASE + 0x04U)
#define IWDG_RLDR     MMIO32(IWDG_BASE + 0x08U)
#define IWDG_STATR    MMIO32(IWDG_BASE + 0x0cU)
#define IWDG_KEY_UNLOCK 0x5555U
#define IWDG_KEY_RELOAD 0xaaaaU
#define IWDG_KEY_START  0xccccU

/* Power control */
#define PWR_BASE              0x40007000U
#define PWR_CTLR              MMIO32(PWR_BASE + 0x00U)
#define PWR_CTLR_VIO_SWCR     (1U << 9U)
#define PWR_CTLR_VSEL_VIO18   (7U << 10U)
#define PWR_CTLR_VIO18_MODE5  (5U << 10U)

/* DAC (channel 2 only) */
#define DAC_BASE       0x40007400U
#define DAC_CTLR       MMIO32(DAC_BASE + 0x00U)
#define DAC_R12BDHR2   MMIO32(DAC_BASE + 0x14U)
#define DAC_CTLR_EN2   (1U << 16U)
#define DAC_CTLR_MASK2 (0xffffU << 16U)

/* Single wire protocol master interface, needed only to give PC6 back its GPIO function */
#define SWPMI_OR      MMIO32(0x40008424U)
#define SWPMI_OR_TBYP (1U << 0U)

/* Alternate function control */
#define AFIO_BASE           0x40010000U
#define AFIO_PCFR1          MMIO32(AFIO_BASE + 0x00U)
/* High speed at low voltage modes of the three IO supply domains, only allowed when these really are at low voltage */
#define AFIO_PCFR1_HSLV_MASK (7U << 16U)
#define AFIO_PCFR1_SWJ_MASK (7U << 24U)
#define AFIO_PCFR1_SWJ_OFF  (4U << 24U)
/* Port is 0 for GPIOA, 1 for GPIOB, .. */
#define AFIO_AFR(port, pin) MMIO32(AFIO_BASE + 0x04U + ((port)*8U) + (((pin) >> 3U) * 4U))

/* USART */
#define USART1             0x40013800U
#define USART_STATR(base)  MMIO32((base) + 0x00U)
#define USART_DATAR(base)  MMIO32((base) + 0x04U)
#define USART_BRR(base)    MMIO32((base) + 0x08U)
#define USART_CTLR1(base)  MMIO32((base) + 0x0cU)
#define USART_CTLR2(base)  MMIO32((base) + 0x10U)
#define USART_CTLR3(base)  MMIO32((base) + 0x14U)
#define USART_STATR_IDLE   (1U << 4U)
#define USART_CTLR1_RE     (1U << 2U)
#define USART_CTLR1_TE     (1U << 3U)
#define USART_CTLR1_IDLEIE (1U << 4U)
#define USART_CTLR1_PS     (1U << 9U)
#define USART_CTLR1_PCE    (1U << 10U)
#define USART_CTLR1_M      (1U << 12U)
#define USART_CTLR1_UE     (1U << 13U)
#define USART_CTLR2_STOP_SHIFT 12U
#define USART_CTLR2_STOP_MASK  (3U << USART_CTLR2_STOP_SHIFT)
#define USART_CTLR3_DMAR   (1U << 6U)
#define USART_CTLR3_DMAT   (1U << 7U)

/* DMA1, channels count from 1 */
#define DMA1_INTFR        MMIO32(0x40020000U)
#define DMA1_INTFCR       MMIO32(0x40020004U)
#define DMA1_CFGR(ch)     MMIO32(0x40020008U + (((ch)-1U) * 0x14U))
#define DMA1_CNTR(ch)     MMIO32(0x4002000cU + (((ch)-1U) * 0x14U))
#define DMA1_PADDR(ch)    MMIO32(0x40020010U + (((ch)-1U) * 0x14U))
#define DMA1_MADDR(ch)    MMIO32(0x40020014U + (((ch)-1U) * 0x14U))
#define DMA1_FLAGS(ch)    (0xfU << (((ch)-1U) * 4U))
#define DMA_CFGR_EN       (1U << 0U)
#define DMA_CFGR_TCIE     (1U << 1U)
#define DMA_CFGR_HTIE     (1U << 2U)
#define DMA_CFGR_MEM2PER  (1U << 4U)
#define DMA_CFGR_CIRC     (1U << 5U)
#define DMA_CFGR_MINC     (1U << 7U)
#define DMA_CFGR_PRIO_HIGH (2U << 12U)
/* Request routing: one byte per channel, holding the request number less one */
#define DMAMUX_CFGR(ch)      MMIO32(0x40020800U + ((((ch)-1U) >> 2U) * 4U))
#define DMAMUX_SHIFT(ch)     ((((ch)-1U) & 3U) * 8U)
#define DMAMUX_REQ_USART1_TX 85U
#define DMAMUX_REQ_USART1_RX 86U

/* Reset and clock control */
#define RCC_BASE     0x40021000U
#define RCC_CTLR     MMIO32(RCC_BASE + 0x00U)
#define RCC_CFGR0    MMIO32(RCC_BASE + 0x04U)
#define RCC_PLLCFGR  MMIO32(RCC_BASE + 0x08U)
#define RCC_INTR     MMIO32(RCC_BASE + 0x0cU)
#define RCC_HBPCENR  MMIO32(RCC_BASE + 0x18U)
#define RCC_HB2PCENR MMIO32(RCC_BASE + 0x1cU)
#define RCC_HB1PCENR MMIO32(RCC_BASE + 0x20U)
#define RCC_CFGR2    MMIO32(RCC_BASE + 0x30U)
#define RCC_PLLCFGR2 MMIO32(RCC_BASE + 0x34U)

#define RCC_CTLR_HSION       (1U << 0U)
#define RCC_CTLR_HSEON       (1U << 16U)
#define RCC_CTLR_HSERDY      (1U << 17U)
#define RCC_CTLR_USBHSPLLON  (1U << 20U)
#define RCC_CTLR_USBHSPLLRDY (1U << 21U)
#define RCC_CTLR_PLLON       (1U << 24U)
#define RCC_CTLR_PLLRDY      (1U << 25U)

#define RCC_CFGR0_SW_MASK   (3U << 0U)
#define RCC_CFGR0_SW_PLL    (2U << 0U)
#define RCC_CFGR0_SWS_MASK  (3U << 2U)
#define RCC_CFGR0_SWS_PLL   (2U << 2U)
#define RCC_CFGR0_HPRE_MASK (0xfU << 4U)
#define RCC_CFGR0_FPRE_MASK (3U << 16U)
#define RCC_CFGR0_FPRE_DIV2 (1U << 16U)
#define RCC_CFGR0_UTMION    (1U << 23U)

#define RCC_PLLCFGR_MUL_MASK    (0x1fU << 0U)
#define RCC_PLLCFGR_MUL_11_5    (0x0aU << 0U)
#define RCC_PLLCFGR_SRC_MASK    (7U << 5U)
#define RCC_PLLCFGR_SRC_HSE     (1U << 5U)
#define RCC_PLLCFGR_SRCDIV_MASK (0x3fU << 8U)
#define RCC_PLLCFGR_SYSSEL_MASK (7U << 28U)
#define RCC_PLLCFGR_SYSGATE     (1U << 31U)

#define RCC_PLLCFGR2_USBHS_SRC_MASK   (3U << 0U)
#define RCC_PLLCFGR2_USBHS_REF_MASK   (3U << 2U)
#define RCC_PLLCFGR2_USBHS_INDIV_MASK (0x1fU << 8U)

#define RCC_HB_DMA1     (1U << 0U)
#define RCC_HB_USBHS    (1U << 11U)
#define RCC_HB2_AFIO    (1U << 0U)
#define RCC_HB2_GPIO_ALL (0x3fU << 2U)
#define RCC_HB2_USART1  (1U << 14U)
#define RCC_HB1_PWR     (1U << 28U)
#define RCC_HB1_DAC     (1U << 29U)
#define RCC_HB1_SWPMI   (1U << 31U)

/* Flash interface */
#define FLASH_ACTLR          MMIO32(0x40022000U)
#define FLASH_ACTLR_SCK_MASK (3U << 0U)
#define FLASH_ACTLR_SCK_DIV4 (2U << 0U)

/* Undocumented system configuration word holding the internal 1.2V regulator trims */
#define SYS_CFGR0            MMIO32(0x5003c000U)
#define SYS_CFGR0_VDD12_MASK ((7U << 4U) | (7U << 14U) | (7U << 17U))
#define SYS_CFGR0_VDD12_EXT  ((1U << 4U) | (1U << 14U) | (1U << 17U))

/* Both cores have a SysTick, running from HCLK. Both sets of compare flags are in the first one's status register. */
#define SYSTICK0_BASE     0xe000f000U
#define SYSTICK1_BASE     0xe000f080U
#define SYSTICK_CTLR(base) MMIO32((base) + 0x00U)
#define SYSTICK_ISR        MMIO32(SYSTICK0_BASE + 0x04U)
#define SYSTICK_CNT(base)  MMIO32((base) + 0x08U)
#define SYSTICK_CMP(base)  MMIO32((base) + 0x10U)
#define SYSTICK_CTLR_EN    (1U << 0U)
#define SYSTICK_CTLR_INTEN (1U << 1U)
#define SYSTICK_CTLR_HCLK  (1U << 2U)
#define SYSTICK_CTLR_RELOAD (1U << 3U)
#define SYSTICK_ISR_V5F    (1U << 1U)

/* Interrupt controller. The arrays of single bits have 32 interrupts per register. */
#define PFIC_BASE          0xe000e000U
#define PFIC_CFGR          MMIO32(PFIC_BASE + 0x048U)
#define PFIC_IENR(n)       MMIO32(PFIC_BASE + 0x100U + ((n)*4U))
#define PFIC_IRER(n)       MMIO32(PFIC_BASE + 0x180U + ((n)*4U))
#define PFIC_IACTR(n)      MMIO32(PFIC_BASE + 0x300U + ((n)*4U))
#define PFIC_IPRIOR(irq)   MMIO8(PFIC_BASE + 0x400U + (irq))
#define PFIC_CFGR_SYSRESET (1U << 7U)
#define PFIC_CFGR_KEY3     0xbeef0000U
/* Used by the V3F to start the V5F, with the address of its first instruction */
#define PFIC_WAKEIP_V5F     MMIO32(0xe000e724U)
#define PFIC_SCTLR          MMIO32(0xe000ed10U)
#define PFIC_SCTLR_WAKE_V5F (1U << 5U)

/* Unique device ID, 96 bits */
#define CH32H4_UID(n) MMIO32(0x1ffff7e8U + ((n)*4U))

#endif /* PLATFORMS_COMMON_CH32H4_CH32H4_H */
