#include "soil_sensor.h"

#include <Arduino.h>

#define SAMPLE_COUNT 20
#define SAMPLE_GAP_MS 5
// Readings further than this outside the calibration range are unknown. The wet
// side is tighter: a wiring fault read about 495 mV, which must not count as wet.
#define WET_MARGIN_MILLIVOLTS 120
#define DRY_MARGIN_MILLIVOLTS 300

soil_reading_t soil_sensor_read(const soil_sensor_t *sensor) {
    long total = 0;
    for (int i = 0; i < SAMPLE_COUNT; i++) {
        total += analogReadMilliVolts(sensor->pin);
        delay(SAMPLE_GAP_MS);
    }

    soil_reading_t reading = {false, (int)(total / SAMPLE_COUNT), 0};

    const int dry = sensor->calibration.dry_air_millivolts;
    const int water = sensor->calibration.water_millivolts;
    if (dry <= water) return reading;  // invalid calibration
    if (reading.millivolts < water - WET_MARGIN_MILLIVOLTS) return reading;
    if (reading.millivolts > dry + DRY_MARGIN_MILLIVOLTS) return reading;

    const int percent = (dry - reading.millivolts) * 100 / (dry - water);
    reading.percent = constrain(percent, 0, 100);
    reading.known = true;
    return reading;
}
