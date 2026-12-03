#pragma once
// Pins and calibration for the demo bud's hardware on the Seeed XIAO ESP32C5.
// The wiring is described in buds/WIRING.md. Change it here, not in each
// sketch.

#include <Arduino.h>

#include "drivers/soil_sensor.h"

#define DEMO_SOIL_PIN D0        // capacitive soil sensor AOUT
#define DEMO_SOIL_POWER_PIN D2  // powers the sensor's VCC
#define DEMO_PUMP_PIN D1        // L293D input 1, high = pump on

// Measured for this sensor powered from D2. Recalibrate if the sensor or its
// supply changes.
static const soil_sensor_t DEMO_SOIL_SENSOR = {
    DEMO_SOIL_PIN, {2150, 695}};  // {dry air mV, water mV}

// Call first thing in setup(). The sensor gets its power from a pin, so it
// reads nothing until this runs. Leave it on: the sensor takes a few
// milliseconds to settle after power-up.
static inline void demo_soil_power_on(void) {
  pinMode(DEMO_SOIL_POWER_PIN, OUTPUT);
  digitalWrite(DEMO_SOIL_POWER_PIN, HIGH);
}
