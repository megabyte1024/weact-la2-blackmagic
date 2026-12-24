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
 * Microsoft OS 2.0 descriptors. These make Windows use its WinUSB driver for an interface without the need for an .inf
 * file. A set consists of a header, and a subset for the configuration. That has one subset for each of the functions,
 * which in turn have the actual features.
 */

#ifndef PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_MICROSOFT_H
#define PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_MICROSOFT_H

#include <stdint.h>
#include <libopencm3/usb/bos.h>

/* D8DD60DF-4589-4CC7-9CD2-659D9E648A9F, announces these descriptors in the BOS */
#define MICROSOFT_OS_DESCRIPTOR_PLATFORM_CAPABILITY_ID \
	{0xd8dd60dfU, 0x4589U, 0x4cc7U, {0x9cU, 0xd2U, 0x65U, 0x9dU, 0x9eU, 0x64U, 0x8aU, 0x9fU}}

/* Windows 8.1, the first version to know about these */
#define MICROSOFT_WINDOWS_VERSION_WINBLUE 0x06030000U

/* Capability data for the BOS */
typedef struct microsoft_os_descriptor_set_information {
	uint32_t dwWindowsVersion;
	uint16_t wMSOSDescriptorSetTotalLength;
	uint8_t bMS_VendorCode;
	uint8_t bAltEnumCode;
} microsoft_os_descriptor_set_information;

#define MICROSOFT_OS_DESCRIPTOR_SET_INFORMATION_SIZE 8U

/* Values for wDescriptorType */
#define MICROSOFT_OS_SET_HEADER                  0U
#define MICROSOFT_OS_SUBSET_HEADER_CONFIGURATION 1U
#define MICROSOFT_OS_SUBSET_HEADER_FUNCTION      2U
#define MICROSOFT_OS_FEATURE_COMPATIBLE_ID       3U
#define MICROSOFT_OS_FEATURE_REG_PROPERTY        4U

typedef struct microsoft_os_feature_descriptor {
	uint16_t wLength;
	uint16_t wDescriptorType;
} microsoft_os_feature_descriptor;

/* Selects a driver */
typedef struct microsoft_os_feature_compatible_id_descriptor {
	microsoft_os_feature_descriptor header;
	uint8_t compatible_id[8];
	uint8_t sub_compatible_id[8];
} microsoft_os_feature_compatible_id_descriptor;

#define MICROSOFT_OS_FEATURE_COMPATIBLE_ID_DESCRIPTOR_SIZE 20U

#define MICROSOFT_OS_COMPATIBLE_ID_NONE   {0U}
#define MICROSOFT_OS_COMPATIBLE_ID_WINUSB {'W', 'I', 'N', 'U', 'S', 'B'}

/* Creates a registry value. The length in the header is filled in when sending this, all others are in bytes. */
typedef struct microsoft_os_feature_registry_property_descriptor {
	microsoft_os_feature_descriptor header;
	uint16_t wPropertyDataType;
	uint16_t wPropertyNameLength;
	const uint16_t *PropertyName;
	uint16_t wPropertyDataLength;
	const void *PropertyData;
} microsoft_os_feature_registry_property_descriptor;

/* Without the name and the data */
#define MICROSOFT_OS_FEATURE_REGISTRY_PROPERTY_DESCRIPTOR_SIZE_BASE 10U

/* A zero terminated UTF-16 string, as value for wPropertyDataType */
#define REG_SZ 1U

/* In all of the following wTotalLength is filled in when sending them */
typedef struct microsoft_os_descriptor_function_subset_header {
	uint16_t wLength;
	uint16_t wDescriptorType;
	uint8_t bFirstInterface;
	uint8_t bReserved;
	uint16_t wTotalLength;

	/* The descriptors for the features one after the other, each of them using the type from above that belongs to it */
	const void *feature_descriptors;
	uint8_t num_feature_descriptors;
} microsoft_os_descriptor_function_subset_header;

#define MICROSOFT_OS_DESCRIPTOR_FUNCTION_SUBSET_HEADER_SIZE 8U

typedef struct microsoft_os_descriptor_config_subset_header {
	uint16_t wLength;
	uint16_t wDescriptorType;
	/* NB: This is the index of the configuration, not its value */
	uint8_t bConfigurationValue;
	uint8_t bReserved;
	uint16_t wTotalLength;

	const microsoft_os_descriptor_function_subset_header *function_subset_headers;
	uint8_t num_function_subset_headers;
} microsoft_os_descriptor_config_subset_header;

#define MICROSOFT_OS_DESCRIPTOR_CONFIG_SUBSET_HEADER_SIZE 8U

typedef struct microsoft_os_descriptor_set_header {
	uint16_t wLength;
	uint16_t wDescriptorType;
	uint32_t dwWindowsVersion;
	uint16_t wTotalLength;

	/* The request to get this set with */
	uint8_t vendor_code;
	uint8_t num_config_subset_headers;
	const microsoft_os_descriptor_config_subset_header *config_subset_headers;
} microsoft_os_descriptor_set_header;

#define MICROSOFT_OS_DESCRIPTOR_SET_HEADER_SIZE 10U

void microsoft_os_register_descriptor_sets(
	usbd_device *dev, const microsoft_os_descriptor_set_header *sets, uint8_t set_count);

#endif /* PLATFORMS_COMMON_CH32H4_LIBOPENCM3_USB_MICROSOFT_H */
