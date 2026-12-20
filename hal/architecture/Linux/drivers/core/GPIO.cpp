/*
 * The MySensors Arduino library handles the wireless radio link and protocol
 * between your home built sensors/actuators and HA controller of choice.
 * The sensors forms a self healing radio network with optional repeaters. Each
 * repeater and gateway builds a routing tables in EEPROM which keeps track of the
 * network topology allowing messages to be routed to nodes.
 *
 * Created by Henrik Ekblad <henrik.ekblad@mysensors.org>
 * Copyright (C) 2013-2022 Sensnology AB
 * Full contributor list: https://github.com/mysensors/MySensors/graphs/contributors
 *
 * Documentation: http://www.mysensors.org
 * Support Forum: http://forum.mysensors.org
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 */

#include "GPIO.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <pigpiod_if2.h>
#include "log.h"

// Declare a single default instance
GPIOClass GPIO = GPIOClass();

GPIOClass::GPIOClass()
{

  // if2
  pi=pigpio_start(NULL,NULL); // local host
	if (chip == NULL) {
		logError("Failed to open pigpiod (pigpio_start)");
	}

	for (int i=0; i<GPIOD_MAX_LINE_DEFINITIONS; i++) {
		gpiod_lines[i] = NULL;
	}

}

GPIOClass::GPIOClass(const GPIOClass& other)
{
	pi = other.pi;
}

GPIOClass::~GPIOClass()
{
	pigpio_stop(pi);
}

void GPIOClass::pinMode(uint8_t pin, uint8_t mode)
{

	if (pin >= GPIOD_MAX_LINE_DEFINITIONS) {
		logError("GPIOClass::pinMode pin number too big: %d >= %d",pin,GPIOD_MAX_LINE_DEFINITIONS);
		return;
	}

	if (mode == OUTPUT) {
		if (set_mode(pi,pin,PI_OUTPUT) != 0) {
			logError("Failure gpiod_line_reques_output for pin %d",pin);
			exit(1);
		} else {
			if (set_mode(pi,pin,PI_INPUT) != 0) {
				logError("Failure gpiod_line_request_input for pin %d",pin);
				exit(1);
			}
		}
	}
}

void GPIOClass::digitalWrite(uint8_t pin, uint8_t value)
{
	if (gpio_write(pi,pin,value) != 0) {
		logError("Failure setting pin %d to value %d",pin,value);
		exit(1);
	}
}

uint8_t GPIOClass::digitalRead(uint8_t pin)
{
	uint8_t value;
	value = gpio_read(pi,pin;
	if (value > 1) {
		logError("Failure getting value from pin %d",pin);
		exit(1);
	}
	return value;
}
/*
 ?
*/
uint8_t GPIOClass::digitalPinToInterrupt(uint8_t pin)
{
	return pin;
}
/*
?
*/
GPIOClass& GPIOClass::operator=(const GPIOClass& other)
{
	if (this != &other) {
		chip = other.chip;
		for (int i = 0; i < GPIOD_MAX_LINE_DEFINITIONS ; ++i) {
			gpiod_lines[i] = other.gpiod_lines[i];
		}
	}
	return *this;
}
