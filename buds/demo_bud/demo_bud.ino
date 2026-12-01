// Demo bud for the Seeed XIAO ESP32C5: connects to the demo hub over Bluetooth.
// Wiring and pins: see buds/WIRING.md and src/DemoHardware.h.
//
// The bud advertises as "Mitty-Bud" and the hub connects to it. Once the hub
// has subscribed it:
//   - sends the soil moisture every few seconds as a READING (unknown if the
//     sensor looks unplugged),
//   - runs the pump when the hub sends a COMMAND, and reports the
//     result with APPLIED,
//   - turns the pump off if the hub is lost.
// Serial monitor at 115200 baud shows what is happening.

#include <MittyBud.h>

// Demo IDs. The hub must use the same ones.
const uint16_t SOIL_COMPONENT = 4;
const uint16_t PUMP_COMPONENT = 5;
const uint16_t SOIL_TYPE = 1;
const uint16_t PUMP_TYPE = 2;
const uint8_t MEMBER_MOISTURE = 1;  // soil sensor: moisture, in percent
const uint8_t MEMBER_POWER = 1;     // pump: on or off

// DEMO ONLY: a key written in the source is not secret. Real buds get
// their own key at pairing.
const uint8_t DEMO_KEY[16] = {'m', 'i', 't', 't', 'y', '-', 'd', 'e',
                              'm', 'o', '-', 'k', 'e', 'y', '0', '1'};

const BudComponent components[] = {
    {0, SOIL_COMPONENT, SOIL_TYPE},
    {1, PUMP_COMPONENT, PUMP_TYPE},
};

const unsigned long READING_INTERVAL_MS = 5000;

pump_t pump;
BudLink hubLink;

bool lastPumpOn = false;
bool pumpChangePending = false;  // report the pump state once the link is ready
unsigned long lastReadingMs = 0;

uint8_t onCommand(void*, uint16_t component, uint8_t member, bool on,
                  uint16_t seconds) {
  if (component != PUMP_COMPONENT || member != MEMBER_POWER)
    return MITTY_REFUSE_UNKNOWN_MEMBER;
  if (!on) {
    pump_stop(&pump);
    return 0;
  }
  // The pump driver enforces its own limit, so a command can never run it
  // longer than that.
  if (seconds == 0 || seconds > PUMP_MAX_RUN_MS / 1000)
    return MITTY_REFUSE_BAD_VALUE;
  if (!pump_start(&pump, seconds * 1000UL)) return MITTY_REFUSE_SAFEGUARD;
  return 0;
}

void onHubLost(void*) {
  Serial.println("Hub lost. Pump off.");
  pump_stop(&pump);
}

void setup() {
  bool pumpReady = pump_begin(&pump, DEMO_PUMP_PIN);
  demo_soil_power_on();
  Serial.begin(115200);
  delay(3000);  // time to reconnect the serial monitor after a reset
  Serial.println("Demo bud started");
  if (!pumpReady) Serial.println("Pump setup failed. The pump will not start.");

  BudLinkConfig config = {};
  config.name = "Mitty-Bud";
  memcpy(config.key, DEMO_KEY, sizeof config.key);
  config.firmwareVersion = 1;
  config.components = components;
  config.componentCount = sizeof components / sizeof components[0];

  hubLink.onCommand(onCommand, nullptr);
  hubLink.onDisconnect(onHubLost, nullptr);
  if (!hubLink.begin(config)) Serial.println("Bluetooth setup failed.");
}

void loop() {
  hubLink.loop();

  // Report every change of the pump, including the timer switching it off.
  bool pumpOn = pump_is_on(&pump);
  if (pumpOn != lastPumpOn) {
    lastPumpOn = pumpOn;
    pumpChangePending = true;
    Serial.println(pumpOn ? "Pump on" : "Pump off");
  }
  if (pumpChangePending &&
      hubLink.sendApplied(PUMP_COMPONENT, MEMBER_POWER, pumpOn))
    pumpChangePending = false;

  if (millis() - lastReadingMs >= READING_INTERVAL_MS) {
    lastReadingMs = millis();
    soil_reading_t reading =
        soil_sensor_read(&DEMO_SOIL_SENSOR);  // takes about 100 ms
    Serial.print(reading.millivolts);
    Serial.print(" mV, ");
    if (reading.known) {
      Serial.print(reading.percent);
      Serial.println("%");
    } else {
      Serial.println("unknown");
    }
    // The reading is as old as the time spent sampling, which is
    // short enough to call 0.
    hubLink.sendReading(SOIL_COMPONENT, MEMBER_MOISTURE, reading.known,
                        reading.percent * 1000, 0);
  }
}
