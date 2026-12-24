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
 * USB device side handling of control requests: standard requests and descriptors as given in chapter 9 of the USB 2.0
 * specification, and Microsoft OS 2.0 descriptors. Everything else is up to the registered callbacks.
 *
 * NB: Both USB and this CPU are little endian, so numbers go out the way they are in memory.
 */

#include <string.h>

#include "general.h"
#include "usbhs.h"

#include <libopencm3/usb/bos.h>
#include <libopencm3/usb/microsoft.h>

#define USBD_MAX_CONTROL_CALLBACKS    4U
#define USBD_MAX_SET_CONFIG_CALLBACKS 4U

/* A request is only valid along with the right direction and recipient, so look at both bytes together */
#define USB_REQUEST(type, request) (((uint32_t)(type) << 8U) | (request))
#define USB_REQUEST_GET(recipient) (USB_REQ_TYPE_IN | USB_REQ_TYPE_STANDARD | (recipient))
#define USB_REQUEST_SET(recipient) (USB_REQ_TYPE_OUT | USB_REQ_TYPE_STANDARD | (recipient))
#define USB_REQUEST_GET_VENDOR     (USB_REQ_TYPE_IN | USB_REQ_TYPE_VENDOR | USB_REQ_TYPE_DEVICE)

/* Standard requests, USB 2.0 table 9-4 */
#define USB_REQ_GET_STATUS        0U
#define USB_REQ_CLEAR_FEATURE     1U
#define USB_REQ_SET_FEATURE       3U
#define USB_REQ_SET_ADDRESS       5U
#define USB_REQ_GET_DESCRIPTOR    6U
#define USB_REQ_GET_CONFIGURATION 8U
#define USB_REQ_SET_CONFIGURATION 9U
#define USB_REQ_GET_INTERFACE     10U
#define USB_REQ_SET_INTERFACE     11U

#define USB_FEATURE_ENDPOINT_HALT 0U

/*
 * At High Speed the interval of an interrupt endpoint is an exponent, for 2^(n - 1) microframes, and at most 16. The
 * shared code has one that is in milliseconds, as for Full Speed. Limit these to 128ms.
 */
#define USB_HS_MAX_INTERRUPT_INTERVAL 11U

#define USB_LANGUAGE_ENGLISH_US 0x0409U
/* The length of a descriptor has to fit a byte, and each character takes two of them */
#define USB_STRING_MAX_LENGTH ((255U - 2U) / 2U)

/* Value of wIndex when asking for a set of Microsoft OS 2.0 descriptors */
#define MICROSOFT_OS_DESCRIPTOR_INDEX 7U

/* What the next event on endpoint 0 is about, USB 2.0 section 8.5.3 */
typedef enum control_stage {
	CONTROL_STAGE_IDLE,
	CONTROL_STAGE_DATA_IN,
	CONTROL_STAGE_DATA_OUT,
	CONTROL_STAGE_STATUS_IN,
	CONTROL_STAGE_STATUS_OUT,
} control_stage_e;

typedef struct control_callback {
	usbd_control_callback function;
	uint8_t type;
	uint8_t type_mask;
} control_callback_s;

struct usbd_device {
	const struct usb_device_descriptor *device_descriptor;
	const struct usb_config_descriptor *config_descriptor;
	const char *const *strings;
	size_t string_count;
	const usb_bos_descriptor *bos;
	const microsoft_os_descriptor_set_header *microsoft_os_sets;
	size_t microsoft_os_set_count;

	control_callback_s control_callbacks[USBD_MAX_CONTROL_CALLBACKS];
	size_t control_callback_count;
	usbd_set_config_callback set_config_callbacks[USBD_MAX_SET_CONFIG_CALLBACKS];
	size_t set_config_callback_count;

	/* Value of the selected configuration, 0 if there is none */
	uint8_t configuration;

	/* The control transfer in progress */
	struct usb_setup_data request;
	control_stage_e stage;
	usbd_control_complete_callback complete;
	uint8_t *buffer;
	uint16_t buffer_size;
	/* The data stage: what to send, how much of it there is, and how much was sent or received so far */
	const uint8_t *data;
	size_t data_length;
	size_t data_done;
	/* The packet being sent is the last one */
	bool data_complete;
};

/* Collects the reply to a request. Whatever goes beyond the size the host asked for is counted, but not stored. */
typedef struct reply {
	uint8_t *buffer;
	size_t size;
	size_t length;
} reply_s;

static struct usbd_device usbd;

static void reply_append(reply_s *const reply, const void *const data, const size_t length)
{
	if (reply->length < reply->size)
		memcpy(reply->buffer + reply->length, data, MIN(length, reply->size - reply->length));
	reply->length += length;
}

static void reply_append_u8(reply_s *const reply, const uint8_t value)
{
	reply_append(reply, &value, sizeof(value));
}

static void reply_append_u16(reply_s *const reply, const uint16_t value)
{
	reply_append(reply, &value, sizeof(value));
}

/* Fill in a length field, now that everything the length covers is there */
static void reply_set_length(reply_s *const reply, const size_t field, const size_t start)
{
	const uint16_t length = reply->length - start;
	reply_s patch = {.buffer = reply->buffer, .size = reply->size, .length = field};
	reply_append_u16(&patch, length);
}

static void usbd_get_config_descriptor(const usbd_device *const dev, reply_s *const reply)
{
	const struct usb_config_descriptor *const config = dev->config_descriptor;
	reply_append(reply, config, USB_DT_CONFIGURATION_SIZE);
	for (size_t i = 0U; i < config->bNumInterfaces; ++i) {
		const struct usb_interface *const interface = &config->interface[i];
		if (interface->iface_assoc)
			reply_append(reply, interface->iface_assoc, USB_DT_INTERFACE_ASSOCIATION_SIZE);
		const struct usb_interface_descriptor *const descriptor = interface->altsetting;
		reply_append(reply, descriptor, USB_DT_INTERFACE_SIZE);
		if (descriptor->extralen)
			reply_append(reply, descriptor->extra, descriptor->extralen);
		for (size_t ep = 0U; ep < descriptor->bNumEndpoints; ++ep) {
			struct usb_endpoint_descriptor endpoint = descriptor->endpoint[ep];
			if (endpoint.bmAttributes == USB_ENDPOINT_ATTR_INTERRUPT)
				endpoint.bInterval = MIN(endpoint.bInterval, USB_HS_MAX_INTERRUPT_INTERVAL);
			reply_append(reply, &endpoint, USB_DT_ENDPOINT_SIZE);
		}
	}
	reply_set_length(reply, offsetof(struct usb_config_descriptor, wTotalLength), 0U);
}

static bool usbd_get_string_descriptor(const usbd_device *const dev, const uint8_t index, reply_s *const reply)
{
	/* The first one is the list of languages the others are available in */
	if (index == 0U) {
		reply_append_u8(reply, 4U);
		reply_append_u8(reply, USB_DT_STRING);
		reply_append_u16(reply, USB_LANGUAGE_ENGLISH_US);
		return true;
	}
	if (index > dev->string_count || dev->request.wIndex != USB_LANGUAGE_ENGLISH_US)
		return false;
	const char *const string = dev->strings[index - 1U];
	const size_t length = MIN(strlen(string), USB_STRING_MAX_LENGTH);
	reply_append_u8(reply, 2U + (length * 2U));
	reply_append_u8(reply, USB_DT_STRING);
	for (size_t i = 0U; i < length; ++i)
		reply_append_u16(reply, (uint8_t)string[i]);
	return true;
}

static void usbd_get_bos_descriptor(const usbd_device *const dev, reply_s *const reply)
{
	const usb_bos_descriptor *const bos = dev->bos;
	const usb_platform_device_capability_descriptor *const capabilities = bos->device_capability_descriptors;
	reply_append(reply, bos, USB_DT_BOS_SIZE);
	for (size_t i = 0U; i < bos->bNumDeviceCaps; ++i) {
		reply_append(reply, &capabilities[i], USB_DCT_PLATFORM_SIZE);
		reply_append(reply, capabilities[i].CapabilityData,
			capabilities[i].device_capability_descriptor.bLength - USB_DCT_PLATFORM_SIZE);
	}
	reply_set_length(reply, offsetof(usb_bos_descriptor, wTotalLength), 0U);
}

static bool usbd_get_descriptor(const usbd_device *const dev, reply_s *const reply)
{
	const uint8_t type = dev->request.wValue >> 8U;
	const uint8_t index = dev->request.wValue & 0xffU;
	if (type == USB_DT_STRING)
		return usbd_get_string_descriptor(dev, index, reply);
	/* There is only one of each of the others */
	if (index != 0U)
		return false;
	switch (type) {
	case USB_DT_DEVICE:
		reply_append(reply, dev->device_descriptor, USB_DT_DEVICE_SIZE);
		return true;
	case USB_DT_CONFIGURATION:
		usbd_get_config_descriptor(dev, reply);
		return true;
	case USB_DT_BOS:
		usbd_get_bos_descriptor(dev, reply);
		return true;
	default:
		return false;
	}
}

static void usbd_append_microsoft_os_function(
	reply_s *const reply, const microsoft_os_descriptor_function_subset_header *const function)
{
	const size_t start = reply->length;
	reply_append(reply, function, MICROSOFT_OS_DESCRIPTOR_FUNCTION_SUBSET_HEADER_SIZE);
	const uint8_t *feature = function->feature_descriptors;
	for (size_t i = 0U; i < function->num_feature_descriptors; ++i) {
		const microsoft_os_feature_descriptor *const header = (const void *)feature;
		if (header->wDescriptorType == MICROSOFT_OS_FEATURE_REG_PROPERTY) {
			/* The name and the data are not part of the structure, but have to go in the middle and at the end of it */
			const microsoft_os_feature_registry_property_descriptor *const property = (const void *)feature;
			const size_t property_start = reply->length;
			reply_append(reply, property, offsetof(microsoft_os_feature_registry_property_descriptor, PropertyName));
			reply_append(reply, property->PropertyName, property->wPropertyNameLength);
			reply_append_u16(reply, property->wPropertyDataLength);
			reply_append(reply, property->PropertyData, property->wPropertyDataLength);
			reply_set_length(reply, property_start, property_start);
			feature += sizeof(*property);
		} else {
			reply_append(reply, feature, header->wLength);
			feature += header->wLength;
		}
	}
	reply_set_length(reply, start + offsetof(microsoft_os_descriptor_function_subset_header, wTotalLength), start);
}

static bool usbd_get_microsoft_os_set(const usbd_device *const dev, reply_s *const reply)
{
	if (dev->request.wValue != 0U || dev->request.wIndex != MICROSOFT_OS_DESCRIPTOR_INDEX)
		return false;
	for (size_t i = 0U; i < dev->microsoft_os_set_count; ++i) {
		const microsoft_os_descriptor_set_header *const set = &dev->microsoft_os_sets[i];
		if (set->vendor_code != dev->request.bRequest)
			continue;
		reply_append(reply, set, MICROSOFT_OS_DESCRIPTOR_SET_HEADER_SIZE);
		for (size_t c = 0U; c < set->num_config_subset_headers; ++c) {
			const microsoft_os_descriptor_config_subset_header *const config = &set->config_subset_headers[c];
			const size_t start = reply->length;
			reply_append(reply, config, MICROSOFT_OS_DESCRIPTOR_CONFIG_SUBSET_HEADER_SIZE);
			for (size_t f = 0U; f < config->num_function_subset_headers; ++f)
				usbd_append_microsoft_os_function(reply, &config->function_subset_headers[f]);
			reply_set_length(
				reply, start + offsetof(microsoft_os_descriptor_config_subset_header, wTotalLength), start);
		}
		reply_set_length(reply, offsetof(microsoft_os_descriptor_set_header, wTotalLength), 0U);
		return true;
	}
	return false;
}

/* The new address must not be used before the status stage is over */
static void usbd_set_address_complete(usbd_device *const dev, struct usb_setup_data *const request)
{
	(void)dev;
	usbhs_set_address(request->wValue);
}

static bool usbd_set_configuration(usbd_device *const dev)
{
	const uint16_t value = dev->request.wValue;
	if (value != 0U && value != dev->config_descriptor->bConfigurationValue)
		return false;
	/* Even if this is the current configuration, everything goes back to its initial state */
	usbhs_ep_disable_all();
	dev->control_callback_count = 0U;
	dev->configuration = value;
	for (size_t i = 0U; i < dev->set_config_callback_count; ++i)
		dev->set_config_callbacks[i](dev, value);
	return true;
}

static bool usbd_interface_valid(const usbd_device *const dev)
{
	return dev->configuration != 0U && dev->request.wIndex < dev->config_descriptor->bNumInterfaces;
}

static bool usbd_set_interface(usbd_device *const dev)
{
	/* There's only one setting to select, but doing so still has to reset the interface's endpoints */
	if (!usbd_interface_valid(dev) || dev->request.wValue != 0U)
		return false;
	const struct usb_interface_descriptor *const descriptor =
		dev->config_descriptor->interface[dev->request.wIndex].altsetting;
	for (size_t i = 0U; i < descriptor->bNumEndpoints; ++i)
		usbhs_ep_set_halted(dev, descriptor->endpoint[i].bEndpointAddress, false);
	return true;
}

static bool usbd_set_endpoint_halted(usbd_device *const dev, const bool halted)
{
	if (dev->request.wValue != USB_FEATURE_ENDPOINT_HALT || !usbhs_ep_enabled(dev->request.wIndex))
		return false;
	usbhs_ep_set_halted(dev, dev->request.wIndex, halted);
	return true;
}

/* Do what the request asks for. Returns false if we don't know how to, or it makes no sense. */
static bool usbd_handle_request(usbd_device *const dev, reply_s *const reply)
{
	const struct usb_setup_data *const request = &dev->request;
	switch (USB_REQUEST(request->bmRequestType, request->bRequest)) {
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_DEVICE), USB_REQ_GET_STATUS):
		/* We are powered by the bus, and can't wake up the host */
		reply_append_u16(reply, 0U);
		return true;
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_DEVICE), USB_REQ_GET_DESCRIPTOR):
		return usbd_get_descriptor(dev, reply);
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_DEVICE), USB_REQ_GET_CONFIGURATION):
		reply_append_u8(reply, dev->configuration);
		return true;
	case USB_REQUEST(USB_REQUEST_SET(USB_REQ_TYPE_DEVICE), USB_REQ_SET_ADDRESS):
		dev->complete = usbd_set_address_complete;
		return true;
	case USB_REQUEST(USB_REQUEST_SET(USB_REQ_TYPE_DEVICE), USB_REQ_SET_CONFIGURATION):
		return usbd_set_configuration(dev);
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_INTERFACE), USB_REQ_GET_STATUS):
		/* This has no bits defined */
		reply_append_u16(reply, 0U);
		return usbd_interface_valid(dev);
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_INTERFACE), USB_REQ_GET_INTERFACE):
		reply_append_u8(reply, 0U);
		return usbd_interface_valid(dev);
	case USB_REQUEST(USB_REQUEST_SET(USB_REQ_TYPE_INTERFACE), USB_REQ_SET_INTERFACE):
		return usbd_set_interface(dev);
	case USB_REQUEST(USB_REQUEST_GET(USB_REQ_TYPE_ENDPOINT), USB_REQ_GET_STATUS):
		if (!usbhs_ep_enabled(request->wIndex))
			return false;
		reply_append_u16(reply, usbhs_ep_halted(request->wIndex) ? 1U : 0U);
		return true;
	case USB_REQUEST(USB_REQUEST_SET(USB_REQ_TYPE_ENDPOINT), USB_REQ_CLEAR_FEATURE):
		return usbd_set_endpoint_halted(dev, false);
	case USB_REQUEST(USB_REQUEST_SET(USB_REQ_TYPE_ENDPOINT), USB_REQ_SET_FEATURE):
		return usbd_set_endpoint_halted(dev, true);
	default:
		return request->bmRequestType == USB_REQUEST_GET_VENDOR && usbd_get_microsoft_os_set(dev, reply);
	}
}

/* Offer the request to the callbacks. The data and its length are those of the reply, or what came with the request. */
static enum usbd_request_return_codes usbd_call_control_callbacks(
	usbd_device *const dev, uint8_t **const data, uint16_t *const length)
{
	for (size_t i = 0U; i < dev->control_callback_count; ++i) {
		const control_callback_s *const callback = &dev->control_callbacks[i];
		if ((dev->request.bmRequestType & callback->type_mask) != callback->type)
			continue;
		const enum usbd_request_return_codes result =
			callback->function(dev, &dev->request, data, length, &dev->complete);
		if (result != USBD_REQ_NEXT_CALLBACK)
			return result;
	}
	return USBD_REQ_NEXT_CALLBACK;
}

static void usbd_send_data(usbd_device *const dev)
{
	const size_t length = MIN(dev->data_length - dev->data_done, USBHS_EP0_SIZE);
	usbhs_ep0_send(dev->data + dev->data_done, length);
	dev->data_done += length;
	/*
	 * The data stage ends with the host having everything it asked for, or with a short packet. So a reply that is
	 * less than asked for, but consists of only full packets, gets an empty one at the end.
	 */
	dev->data_complete = length < USBHS_EP0_SIZE || dev->data_done == dev->request.wLength;
}

static void usbd_refuse_request(usbd_device *const dev)
{
	/* This lasts until the next SETUP packet */
	dev->stage = CONTROL_STAGE_IDLE;
	usbhs_ep0_stall();
}

/* All that belongs to the request is here, so carry it out and continue with the reply or the status stage */
static void usbd_execute_request(usbd_device *const dev, uint16_t length)
{
	uint8_t *data = dev->buffer;
	enum usbd_request_return_codes result = usbd_call_control_callbacks(dev, &data, &length);
	if (result == USBD_REQ_NEXT_CALLBACK) {
		reply_s reply = {.buffer = dev->buffer, .size = length, .length = 0U};
		result = usbd_handle_request(dev, &reply) ? USBD_REQ_HANDLED : USBD_REQ_NOTSUPP;
		length = MIN(length, reply.length);
	}

	if (result != USBD_REQ_HANDLED)
		usbd_refuse_request(dev);
	else if ((dev->request.bmRequestType & USB_REQ_TYPE_IN) && dev->request.wLength) {
		dev->stage = CONTROL_STAGE_DATA_IN;
		dev->data = data;
		/* Callbacks don't always care for how much the host asked for */
		dev->data_length = MIN(length, dev->request.wLength);
		dev->data_done = 0U;
		usbd_send_data(dev);
	} else {
		dev->stage = CONTROL_STAGE_STATUS_IN;
		usbhs_ep0_send(NULL, 0U);
	}
}

void usbd_handle_setup(usbd_device *const dev, const struct usb_setup_data *const request)
{
	/* If there still is a transfer in progress, then the host gave up on it */
	dev->request = *request;
	dev->complete = NULL;
	const uint16_t length = request->wLength;
	if ((request->bmRequestType & USB_REQ_TYPE_IN) || length == 0U)
		usbd_execute_request(dev, MIN(length, dev->buffer_size));
	else if (length <= dev->buffer_size) {
		dev->stage = CONTROL_STAGE_DATA_OUT;
		dev->data_done = 0U;
		usbhs_ep0_receive();
	} else
		usbd_refuse_request(dev);
}

static void usbd_complete_request(usbd_device *const dev)
{
	dev->stage = CONTROL_STAGE_IDLE;
	if (dev->complete)
		dev->complete(dev, &dev->request);
}

void usbd_handle_ep0_sent(usbd_device *const dev)
{
	if (dev->stage == CONTROL_STAGE_STATUS_IN)
		usbd_complete_request(dev);
	else if (dev->stage == CONTROL_STAGE_DATA_IN) {
		if (dev->data_complete) {
			dev->stage = CONTROL_STAGE_STATUS_OUT;
			usbhs_ep0_receive();
		} else
			usbd_send_data(dev);
	}
}

void usbd_handle_ep0_received(usbd_device *const dev, const uint8_t *const data, const uint16_t length)
{
	if (dev->stage == CONTROL_STAGE_STATUS_OUT)
		usbd_complete_request(dev);
	else if (dev->stage == CONTROL_STAGE_DATA_OUT) {
		const size_t count = MIN(length, dev->request.wLength - dev->data_done);
		memcpy(dev->buffer + dev->data_done, data, count);
		dev->data_done += count;
		if (dev->data_done == dev->request.wLength)
			usbd_execute_request(dev, dev->data_done);
		else if (length == USBHS_EP0_SIZE)
			usbhs_ep0_receive();
		else
			/* This was the end of the data, but there should have been more */
			usbd_refuse_request(dev);
	}
}

void usbd_handle_bus_reset(usbd_device *const dev)
{
	dev->stage = CONTROL_STAGE_IDLE;
	dev->configuration = 0U;
}

usbd_device *usbd_init(const usbd_driver *const driver, const struct usb_device_descriptor *const device_descriptor,
	const struct usb_config_descriptor *const config_descriptor, const char *const *const strings,
	const int string_count, uint8_t *const control_buffer, const uint16_t control_buffer_size)
{
	(void)driver;
	usbd = (struct usbd_device){
		.device_descriptor = device_descriptor,
		.config_descriptor = config_descriptor,
		.strings = strings,
		.string_count = string_count,
		.buffer = control_buffer,
		.buffer_size = control_buffer_size,
	};
	usbhs_init();
	return &usbd;
}

void usbd_register_bos_descriptor(usbd_device *const dev, const usb_bos_descriptor *const bos)
{
	dev->bos = bos;
}

void microsoft_os_register_descriptor_sets(
	usbd_device *const dev, const microsoft_os_descriptor_set_header *const sets, const uint8_t set_count)
{
	dev->microsoft_os_sets = sets;
	dev->microsoft_os_set_count = set_count;
}

int usbd_register_control_callback(
	usbd_device *const dev, const uint8_t type, const uint8_t type_mask, const usbd_control_callback callback)
{
	if (dev->control_callback_count == USBD_MAX_CONTROL_CALLBACKS)
		return -1;
	dev->control_callbacks[dev->control_callback_count++] =
		(control_callback_s){.function = callback, .type = type, .type_mask = type_mask};
	return 0;
}

int usbd_register_set_config_callback(usbd_device *const dev, const usbd_set_config_callback callback)
{
	if (dev->set_config_callback_count == USBD_MAX_SET_CONFIG_CALLBACKS)
		return -1;
	dev->set_config_callbacks[dev->set_config_callback_count++] = callback;
	return 0;
}
