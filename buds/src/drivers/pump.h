#pragma once
// A pump switched by one logic pin (high = on), such as one L293D input.

#include <stdbool.h>
#include <stdint.h>

#include <esp_timer.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PUMP_MAX_RUN_MS 30000u

// Declare as a global or static so it starts zeroed and outlives its timer.
// Only the pump_ functions should touch the fields.
typedef struct {
    uint8_t pin;
    esp_timer_handle_t timer;
    volatile bool on;  // also written by the timer task
} pump_t;

// Call first thing in setup(). Turns the pump off and creates the auto-off timer.
// If this returns false, the pump will refuse to start.
bool pump_begin(pump_t *pump, uint8_t pin);

// Starts a timed run. Returns false, changing nothing, if the duration is 0 or
// over PUMP_MAX_RUN_MS, the pump is already running, or the timer is unavailable.
// Does not block. A timer turns the pump off even if loop() is busy.
bool pump_start(pump_t *pump, uint32_t duration_ms);

void pump_stop(pump_t *pump);

bool pump_is_on(const pump_t *pump);

#ifdef __cplusplus
}
#endif
