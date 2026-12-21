/*
 * The MySensors Arduino library handles the wireless radio link and protocol
 * between your home built sensors/actuators and HA controller of choice.
 *
 * GPIO backend rewritten for the Linux character device GPIO interface
 * (libgpiod 1.6.x C++ bindings, /dev/gpiochip0) replacing /sys/class/gpio.
 *
 * Copyright (C) 2013-2026 Sensnology AB
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 */

#include "GPIO.h"

#include <gpiod.hpp>
#include <memory>
#include <map>
#include <stdexcept>

// Declared in GPIO.h or here; used by interrupt.cpp to share the chip handle.
gpiod::chip &getChip();

#include "log.h"

static const char *GPIO_CHIP_DEVICE = "/dev/gpiochip0";

// Declare a single default instance
GPIOClass GPIO = GPIOClass();

// Shared chip handle. Not static: interrupt.cpp also uses it.
gpiod::chip &getChip()
{
	static std::unique_ptr<gpiod::chip> chip;
	static bool initialized = false;
	if (!initialized) {
		try {
			chip.reset(new gpiod::chip(GPIO_CHIP_DEVICE));
			initialized = true;
		} catch (const std::exception &e) {
			logError("Could not open %s: %s", GPIO_CHIP_DEVICE, e.what());
			exit(1);
		}
	}
	return *chip;
}

namespace
{
const char *GPIO_CONSUMER = "MySensors";

// One requested line per pin, kept open between calls (same semantics as
// the old exportedPins bookkeeping).
std::map<uint8_t, std::shared_ptr<gpiod::line> > requestedLines;

void requestLine(uint8_t pin, int direction, int defaultVal)
{
	// Release a previous request first: a line cannot be re-requested
	// with different settings while it is in use.
	requestedLines.erase(pin);

	try {
		std::shared_ptr<gpiod::line> line(
		    new gpiod::line(getChip().get_line(pin)));

		gpiod::line_request request;
		request.consumer = GPIO_CONSUMER;
		request.request_type = direction;

		if (direction == gpiod::LINE_REQUEST_DIR_OUT) {
			line->request(request, defaultVal);
		} else {
			line->request(request);
		}

		requestedLines[pin] = line;
	} catch (const std::exception &e) {
		logError("gpiod: failed to request pin %u: %s", pin, e.what());
		exit(1);
	}
}
} // namespace

GPIOClass::GPIOClass()
{
	lastPinNum = 0;

	// Number of lines available on the default chip, equivalent to the
	// old gpiochip base/ngpio scan.
	try {
		lastPinNum = getChip().get_info().num_lines() - 1;
	} catch (const std::exception &e) {
		logError("gpiod: could not read chip info from %s: %s",
		         GPIO_CHIP_DEVICE, e.what());
		exit(1);
	}

	exportedPins = new uint8_t[lastPinNum + 1];
	for (int i = 0; i < lastPinNum + 1; ++i) {
		exportedPins[i] = 0;
	}
}

GPIOClass::GPIOClass(const GPIOClass& other)
{
	lastPinNum = other.lastPinNum;

	// Share the underlying chip handle; the requested-lines map is
	// process-global state, like the old exportedPins was per-class state.
	exportedPins = new uint8_t[lastPinNum + 1];
	for (int i = 0; i < lastPinNum + 1; ++i) {
		exportedPins[i] = other.exportedPins[i];
	}
}

GPIOClass::~GPIOClass()
{
	// Releasing all requested lines happens when the static map is
	// destroyed; nothing to unexport with gpiod.
	requestedLines.clear();

	delete[] exportedPins;
	exportedPins = 0;
}

void GPIOClass::pinMode(uint8_t pin, uint8_t mode)
{
	if (pin > lastPinNum) {
		return;
	}

	if (mode == PIN_INPUT) {
		requestLine(pin, gpiod::LINE_REQUEST_DIR_IN, 0);
	} else {
		// Drive LOW by default on request, like the old code which wrote
		// the direction first and let value follow.
		requestLine(pin, gpiod::LINE_REQUEST_DIR_OUT, 0);
	}

	exportedPins[pin] = 1;
}

void GPIOClass::digitalWrite(uint8_t pin, uint8_t value)
{
	if (pin > lastPinNum) {
		return;
	}
	if (0 == exportedPins[pin]) {
		pinMode(pin, PIN_OUTPUT);
	}

	try {
		requestedLines[pin]->set_value(value ? 1 : 0);
	} catch (const std::exception &e) {
		logError("digitalWrite: failed to write pin %u: %s", pin, e.what());
	}
}

uint8_t GPIOClass::digitalRead(uint8_t pin)
{
	if (pin > lastPinNum) {
		return 0;
	}
	if (0 == exportedPins[pin]) {
		pinMode(pin, PIN_INPUT);
	}

	int value = 0;
	try {
		value = requestedLines[pin]->get_value();
	} catch (const std::exception &e) {
		logError("digitalRead: failed to read pin %u: %s", pin, e.what());
		value = 0;
	}
	return value;
}

uint8_t GPIOClass::digitalPinToInterrupt(uint8_t pin)
{
	return pin;
}

GPIOClass& GPIOClass::operator=(const GPIOClass& other)
{
	if (this != &other) {
		lastPinNum = other.lastPinNum;

		delete[] exportedPins;
		exportedPins = new uint8_t[lastPinNum + 1];
		for (int i = 0; i < lastPinNum + 1; ++i) {
			exportedPins[i] = other.exportedPins[i];
		}
	}
	return *this;
}
