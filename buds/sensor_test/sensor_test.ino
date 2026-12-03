// Soil moisture sensor test for the Seeed XIAO ESP32C5.
// Wiring: sensor GND -> GND, VCC -> D2, AOUT -> D0. See buds/WIRING.md.
// Serial monitor: 115200 baud.

const int SOIL_PIN = D0;
const int SOIL_POWER_PIN = D2;  // powers the sensor's VCC
const int PUMP_PIN = D1;        // L293D input 1, held low so the pump stays off

const int SAMPLE_COUNT = 20;

// Calibration for this sensor, powered from D2.
const int DRY_AIR_MV = 2150;  // 0%
const int WATER_MV = 695;     // 100%
// Readings further than this outside the calibration range are treated as
// unknown. The wet side is tighter: a wiring fault read about 495 mV.
const int WET_MARGIN_MV = 120;
const int DRY_MARGIN_MV = 300;

void setup() {
  pinMode(SOIL_POWER_PIN, OUTPUT);
  digitalWrite(SOIL_POWER_PIN, HIGH);
  digitalWrite(PUMP_PIN, LOW);
  pinMode(PUMP_PIN, OUTPUT);

  Serial.begin(115200);
  delay(3000);  // time to reconnect the serial monitor after a reset
  Serial.println("Sensor test started");
}

void loop() {
  // Average several samples to reduce noise.
  long total = 0;
  for (int i = 0; i < SAMPLE_COUNT; i++) {
    total += analogReadMilliVolts(SOIL_PIN);
    delay(5);
  }

  int millivolts = total / SAMPLE_COUNT;

  Serial.print(millivolts);
  Serial.print(" mV, ");
  if (millivolts < WATER_MV - WET_MARGIN_MV ||
      millivolts > DRY_AIR_MV + DRY_MARGIN_MV) {
    Serial.println("unknown (check the sensor wiring)");
  } else {
    int percent = (DRY_AIR_MV - millivolts) * 100 / (DRY_AIR_MV - WATER_MV);
    Serial.print(constrain(percent, 0, 100));
    Serial.println("%");
  }
  delay(900);
}
