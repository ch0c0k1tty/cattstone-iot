#include "pump.h"

#include <Arduino.h>

static void switch_off(pump_t *pump) {
    digitalWrite(pump->pin, LOW);
    pump->on = false;
}

static void on_timeout(void *arg) {
    switch_off((pump_t *)arg);
}

bool pump_begin(pump_t *pump, uint8_t pin) {
    if (pump->timer != NULL) {  // already set up
        pump_stop(pump);
        return pin == pump->pin;
    }

    pump->pin = pin;
    pump->on = false;
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);

    const esp_timer_create_args_t args = {
        .callback = on_timeout,
        .arg = pump,
        .name = "pump-off",
    };
    if (esp_timer_create(&args, &pump->timer) != ESP_OK) {
        pump->timer = NULL;
        return false;
    }
    return true;
}

bool pump_start(pump_t *pump, uint32_t duration_ms) {
    if (pump->timer == NULL || pump->on) return false;
    if (duration_ms == 0 || duration_ms > PUMP_MAX_RUN_MS) return false;

    // Arm the auto-off before switching on, so the pump never runs without it.
    pump->on = true;
    if (esp_timer_start_once(pump->timer, (uint64_t)duration_ms * 1000) != ESP_OK) {
        pump->on = false;
        return false;
    }
    digitalWrite(pump->pin, HIGH);
    // If the timer already fired, make sure the pin did not stay high.
    if (!pump->on) digitalWrite(pump->pin, LOW);
    return true;
}

void pump_stop(pump_t *pump) {
    if (pump->timer == NULL) return;  // never set up
    esp_timer_stop(pump->timer);      // fails harmlessly if not running
    switch_off(pump);
}

bool pump_is_on(const pump_t *pump) {
    return pump->on;
}
