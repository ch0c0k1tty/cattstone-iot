# Demo bud wiring

The demo bud is a Seeed XIAO ESP32C5 on a breadboard with a capacitive soil moisture sensor and a small water pump driven by an L293D. USB-C powers everything. The pins and calibration live in [`src/DemoHardware.h`](src/DemoHardware.h).

## Parts

| Part | Notes |
|------|-------|
| Seeed XIAO ESP32C5 | Powered and programmed over USB-C. |
| Capacitive soil moisture sensor v1.2 | 3-wire cable: black is GND, red is VCC, yellow is AOUT. |
| L293D motor driver (16-pin DIP) | Switches the pump. |
| Small DC water pump | Red and black wires. |
| 10 kΩ resistor | D1 to the − rail. |
| 100 µF electrolytic capacitor | Across the rails near the L293D, long leg to +. |

## Rails

| From | To |
|------|----|
| XIAO VBUS (5 V) | + rail |
| XIAO GND | − rail |

## Soil sensor

| Sensor | XIAO |
|--------|------|
| GND (black) | − rail |
| VCC (red) | D2 |
| AOUT (yellow) | D0 |

The sensor is powered from D2, so the firmware sets D2 high at start-up (`demo_soil_power_on()`).

## L293D

Notch up, pin 1 at the top left. Pins 1 to 8 run down the left side and 9 to 16 up the right side.

| Pin | Connect to |
|-----|------------|
| 1 (enable 1) | + rail |
| 2 (input 1) | D1 |
| 3 (output 1) | pump red wire |
| 4, 5, 12, 13 (ground) | − rail |
| 6 (output 2) | pump black wire |
| 7 (input 2) | − rail |
| 8 (motor supply) | + rail |
| 16 (logic supply) | + rail |
| 9 to 11, 14, 15 | leave empty |

## Extras

- **10 kΩ resistor from D1 to the − rail** keeps the pump off while the XIAO boots.
- **100 µF capacitor across the + and − rails near the L293D**, long leg to +, smooths the pump's start-up current.

## To confirm

These notes were written from a wiring plan and photos of the build, not from tracing the board:

- **Calibration.** Recheck the readings (2150 mV dry, 695 mV in water) with the sensor powered from D2.

## Notes

- The pump driver limits a run to 30 seconds (`PUMP_MAX_RUN_MS`).
- The build has no transistor. The L293D does the switching.
