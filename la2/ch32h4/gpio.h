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

#ifndef PLATFORMS_COMMON_CH32H4_GPIO_H
#define PLATFORMS_COMMON_CH32H4_GPIO_H

#include "ch32h4.h"

#define GPIOA 0x40010800U
#define GPIOB 0x40010c00U
#define GPIOC 0x40011000U
#define GPIOD 0x40011400U
#define GPIOE 0x40011800U
#define GPIOF 0x40011c00U

#define GPIO_PIN(n) (1U << (n))

/* The configuration registers hold 4 bits per pin, 8 pins per register */
#define GPIO_CFGR(port, pin) MMIO32((port) + (((pin) >> 3U) * 4U))
#define GPIO_INDR(port)      MMIO32((port) + 0x08U)
#define GPIO_OUTDR(port)     MMIO32((port) + 0x0cU)
#define GPIO_BSHR(port)      MMIO32((port) + 0x10U)
#define GPIO_BCR(port)       MMIO32((port) + 0x14U)
/* 2 bits per pin */
#define GPIO_SPEED(port) MMIO32((port) + 0x1cU)

#define GPIO_MODE_ANALOG     0x0U
#define GPIO_MODE_FLOAT      0x4U
#define GPIO_MODE_PULL       0x8U /* Up if the output bit is set, down if it is clear */
#define GPIO_MODE_OUTPUT     0x1U
#define GPIO_MODE_OPEN_DRAIN 0x5U
#define GPIO_MODE_AF         0x9U

#define GPIO_SPEED_LOW       0U
#define GPIO_SPEED_MEDIUM    1U
#define GPIO_SPEED_HIGH      2U
#define GPIO_SPEED_VERY_HIGH 3U

static inline void gpio_set(const uint32_t port, const uint16_t pins)
{
	GPIO_BSHR(port) = pins;
}

static inline void gpio_clear(const uint32_t port, const uint16_t pins)
{
	GPIO_BCR(port) = pins;
}

static inline uint16_t gpio_get(const uint32_t port, const uint16_t pins)
{
	return (uint16_t)GPIO_INDR(port) & pins;
}

static inline void gpio_set_val(const uint32_t port, const uint16_t pins, const bool val)
{
	if (val)
		gpio_set(port, pins);
	else
		gpio_clear(port, pins);
}

/* NB: Unlike the functions above, these take a pin number, not a mask */
static inline void gpio_mode(const uint32_t port, const uint8_t pin, const uint32_t mode)
{
	const uint32_t shift = (pin & 7U) * 4U;
	GPIO_CFGR(port, pin) = (GPIO_CFGR(port, pin) & ~(0xfU << shift)) | (mode << shift);
}

static inline void gpio_speed(const uint32_t port, const uint8_t pin, const uint32_t speed)
{
	const uint32_t shift = pin * 2U;
	GPIO_SPEED(port) = (GPIO_SPEED(port) & ~(3U << shift)) | (speed << shift);
}

#endif /* PLATFORMS_COMMON_CH32H4_GPIO_H */
