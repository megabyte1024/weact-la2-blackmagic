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
#include "general.h"
#include "platform.h"
#include "serialno.h"
#include "ch32h4.h"

char serial_no[DFU_SERIAL_LENGTH];

void read_serial_number(void)
{
	/* 24 hexadecimal digits, most significant one of each word first */
	for (size_t i = 0; i < DFU_SERIAL_LENGTH - 1U; ++i) {
		const uint32_t nibble = (CH32H4_UID(i >> 3U) >> ((7U - (i & 7U)) * 4U)) & 0xfU;
		serial_no[i] = (char)(nibble > 9U ? 'A' + nibble - 10U : '0' + nibble);
	}
	serial_no[DFU_SERIAL_LENGTH - 1U] = '\0';
}
