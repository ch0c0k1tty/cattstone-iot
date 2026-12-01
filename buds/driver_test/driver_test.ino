// USB test for the bud drivers on the Seeed XIAO ESP32C5.
// Wiring: sensor AOUT -> D0 (VCC -> 3V3), L293D input 1 -> D1.
//
// Serial monitor at 115200 baud. Type a command and press Enter:
//   on <seconds>   run the pump for 1 to 30 seconds
//   off            stop the pump
// The pump never starts on its own.

#include <MittyBud.h>

const soil_sensor_t soil = {D0, {2150, 695}};  // pin, {dry air mV, water mV}
pump_t pump;

const unsigned long PRINT_INTERVAL_MS = 1000;
const size_t MAX_COMMAND_LENGTH = 16;

String line;
bool lineTooLong = false;
bool wasOn = false;
unsigned long lastPrintMs = 0;

void handleCommand(const String& command) {
  if (command == "off") {
    pump_stop(&pump);
    return;
  }
  if (command.startsWith("on ")) {
    long seconds = command.substring(3).toInt();
    if (seconds >= 1 && seconds <= 30 && pump_start(&pump, seconds * 1000UL)) return;
    Serial.println("Refused: use 1 to 30 seconds, with the pump off.");
    return;
  }
  Serial.println("Commands: on <seconds>, off");
}

void readCommands() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line.trim();
      if (lineTooLong) Serial.println("Command too long.");
      else if (line.length() > 0) handleCommand(line);
      line = "";
      lineTooLong = false;
    } else if (line.length() < MAX_COMMAND_LENGTH) {
      line += c;
    } else {
      lineTooLong = true;
    }
  }
}

void setup() {
  bool pumpReady = pump_begin(&pump, D1);
  Serial.begin(115200);
  delay(3000);  // time to reconnect the serial monitor after a reset
  Serial.println("Driver test started. Commands: on <seconds>, off");
  if (!pumpReady) Serial.println("Pump setup failed. The pump will not start.");
}

void loop() {
  readCommands();

  if (pump_is_on(&pump) != wasOn) {
    wasOn = pump_is_on(&pump);
    Serial.println(wasOn ? "Pump on" : "Pump off");
  }

  if (millis() - lastPrintMs >= PRINT_INTERVAL_MS) {
    lastPrintMs = millis();
    soil_reading_t reading = soil_sensor_read(&soil);
    Serial.print(reading.millivolts);
    Serial.print(" mV, ");
    if (reading.known) {
      Serial.print(reading.percent);
      Serial.println("%");
    } else {
      Serial.println("unknown");
    }
  }
}
