/*
 * The MySensors Arduino library handles the wireless radio link and protocol
 * between your home built sensors/actuators and HA controller of choice.
 *
 * GPIO backend rewritten for the Linux character device GPIO interface
 * (libgpiod 2.x C++ bindings, gpiod.hpp, /dev/gpiochip0) replacing
 * /sys/class/gpio. Same public interface as the sysfs version.
 *
 * Copyright (C) 2013-2026 Sensnology AB
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 */

#include "GPIO.h"

#include <gpiod.hpp>
// edits
#define DIRECTION_INPUT GPIOD_LINE_DIRECTIN_INPUT
#define DIRECTION_OUTPUT GPIOD_LINE_DIRECTION_OUTPUT
// end edits
#include <memory>
#include <map>
#include <stdexcept>

#include "log.h"

static const char *GPIO_CHIP_DEVICE = "/dev/gpiochip0";
static const char *GPIO_CONSUMER = "MySensors";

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
// One active line_request per pin, kept open between calls (same semantics
// as the old exportedPins bookkeeping). A new request on the same pin
// releases the previous one first: a line cannot be re-requested with
// different settings while it is in use.
std::map<uint8_t, std::shared_ptr<gpiod::line_request> > requestedLines;

void requestLine(uint8_t pin, gpiod::line::direction direction,
                 gpiod::line::value defaultVal)
{
	requestedLines.erase(pin);

	try {
		gpiod::line_settings settings;
		settings.set_direction(direction);
		if (direction == gpiod::line::DIRECTION_OUTPUT) {
			settings.set_output_value(defaultVal);
		}

		gpiod::request_builder builder = getChip().prepare_request();
		builder.set_consumer(GPIO_CONSUMER);
		builder.add_line_settings(pin, settings);

		requestedLines[pin] = std::shared_ptr<gpiod::line_request>(
		    new gpiod::line_request(builder.do_request()));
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
		lastPinNum = getChip().get_num_lines() - 1;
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

	// The requested-lines map is process-global state, like the old
	// exportedPins was per-class state.
	exportedPins = new uint8_t[lastPinNum + 1];
	for (int i = 0; i < lastPinNum + 1; ++i) {
		exportedPins[i] = other.exportedPins[i];
	}
}

GPIOClass::~GPIOClass()
{
	// All line requests are released when the static map is destroyed;
	// nothing to unexport with gpiod.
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
		requestLine(pin, gpiod::line::DIRECTION_INPUT, gpiod::line::VALUE_INACTIVE);
	} else {
		// Drive LOW by default on request, like the old code which wrote
		// the direction first and let value follow.
		requestLine(pin, gpiod::line::DIRECTION_OUTPUT, gpiod::line::VALUE_INACTIVE);
	}

	exportedPins[pin] = 1;
}

void GPIOClass::digitalWrite(uint8_t pin, uint8_t value)
{
	if (pin > lastPinNum) {
		return;
	}
	if (0 == exportedPins[pin]) {
		pinMode(pin, OUTPUT);
	}

	try {
		requestedLines[pin]->set_value(pin,
		    value ? gpiod::line::VALUE_ACTIVE : gpiod::line::VALUE_INACTIVE);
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
		pinMode(pin, INPUT);
	}

	gpiod::line::value value = gpiod::line::VALUE_INACTIVE;
	try {
		value = requestedLines[pin]->get_value(pin);
	} catch (const std::exception &e) {
		logError("digitalRead: failed to read pin %u: %s", pin, e.what());
		value = gpiod::line::VALUE_INACTIVE;
	}
	return value == gpiod::line::VALUE_ACTIVE ? 1 : 0;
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
