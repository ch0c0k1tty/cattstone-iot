#pragma once
// Capacitive soil moisture sensor with an analog output.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Output voltages measured for one particular sensor. Recalibrate if the sensor
// or its supply voltage changes.
typedef struct {
    int dry_air_millivolts;  // 0%
    int water_millivolts;    // 100%, lower than dry air
} soil_calibration_t;

typedef struct {
    bool known;      // false when the voltage is far outside the calibrated range
    int millivolts;
    int percent;     // 0 to 100 on the air-to-water scale; only valid when known
} soil_reading_t;

typedef struct {
    uint8_t pin;
    soil_calibration_t calibration;
} soil_sensor_t;

// Takes about 100 ms. A loose signal wire can still give a believable value.
soil_reading_t soil_sensor_read(const soil_sensor_t *sensor);

#ifdef __cplusplus
}
#endif
