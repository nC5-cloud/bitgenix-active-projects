&#x20;================================================================

&#x20; Smart Multi-Sensor Diagnostic System — STM32 Blue Pill Guide

================================================================



BOARD SETUP IN ARDUINO IDE

\---------------------------

1\. File → Preferences → Additional Board URLs, add:

&#x20;  https://github.com/stm32duino/BoardManagerFiles/raw/main/package\_stm\_index.json

2\. Tools → Board Manager → search "STM32" → install "STM32 MCU based boards"

3\. Tools → Board → STM32 MCU based boards → Generic STM32F1 series

4\. Tools → Board part number → BluePill F103C8

5\. Tools → Upload method → STLink (you need an ST-Link V2 dongle)

6\. Tools → U(S)ART support → Enabled (generic Serial)



LIBRARIES TO INSTALL (Tools → Manage Libraries)

\-------------------------------------------------

\- U8g2  by oliver

\- DHT sensor library  by Adafruit

\- MFRC522  by GithubCommunity



IMPORTANT POWER NOTE

\--------------------

Blue Pill runs on 3.3V logic. ALL sensor VCC = 3.3V.

Do NOT connect any sensor VCC to 5V on Blue Pill.

If powering the board from USB, the 5V pin outputs USB 5V —

do not use this for sensors, use the 3.3V pin.



================================================================

PIN MAP — COMPLETE

================================================================



BUTTONS (wire between pin and GND — no resistors needed)

\---------

UP     → PA0

DOWN   → PA1

SELECT → PA2

BACK   → PA3

TEST   → PA4



OLED SH1106 (I2C)

\------------------

VCC → 3.3V

GND → GND

SDA → PB7

SCL → PB6



SENSORS

\--------

Sensor              Pin         Notes

\------------------------------------------------------------

HC-SR04 TRIG        PB0         Digital output from Arduino

HC-SR04 ECHO        PB1         Digital input to Arduino

HC-SR04 VCC         3.3V

HC-SR04 GND         GND



RFID MFRC522        SPI1

&#x20; SS  (SDA)         PA15

&#x20; RST               PA8

&#x20; SCK               PA5        !! shared with DHT data pin

&#x20; MOSI              PA7

&#x20; MISO              PA6

&#x20; VCC               3.3V       !! NOT 5V, will damage chip

&#x20; GND               GND



DHT11 / DHT22

&#x20; DATA              PA5        !! shared with RFID SCK

&#x20; VCC               3.3V

&#x20; GND               GND

&#x20; (put 10k resistor between DATA and 3.3V)



IR Obstacle

&#x20; OUT               PB3

&#x20; VCC               3.3V

&#x20; GND               GND



PIR Motion

&#x20; OUT               PB4

&#x20; VCC               3.3V

&#x20; GND               GND



DS18B20 Temperature

&#x20; DATA              PA5        !! shared with DHT and RFID SCK

&#x20; VCC               3.3V

&#x20; GND               GND

&#x20; (put 4.7k resistor between DATA and 3.3V)



ANALOG SLOT A (PA6) — plug ONE sensor at a time

&#x20; LDR light         SIG → PA6

&#x20; Water level       SIG → PA6

&#x20; UV GUVA-S12SD     SIG → PA6  (3.3V only)

&#x20; All VCC → 3.3V, GND → GND



ANALOG SLOT B (PA7) — plug ONE sensor at a time

&#x20; Flame             AO  → PA7

&#x20; Soil moisture     SIG → PA7

&#x20; Hall magnetic     SIG → PA7

&#x20; Rain sensor       AO  → PA7

&#x20; Pulse KY-039      SIG → PA7

&#x20; All VCC → 3.3V, GND → GND



I2C SLOT (PB7/PB6) — plug ONE sensor at a time

&#x20; TCS34725 Colour

&#x20;   SDA → PB7,  SCL → PB6,  VCC → 3.3V,  GND → GND

&#x20;   I2C address: 0x29



&#x20; MAX30100 Heart Rate + SpO2

&#x20;   SDA → PB7,  SCL → PB6,  VCC → 3.3V,  GND → GND

&#x20;   I2C address: 0x57

&#x20;   !! 3.3V STRICTLY — 5V will permanently burn this chip !!



&#x20; MPU-6050 Accel + Gyro

&#x20;   SDA → PB7,  SCL → PB6,  VCC → 3.3V,  GND → GND

&#x20;   AD0 → GND  (sets I2C address to 0x68)



================================================================

SHARED PIN CONFLICTS — READ THIS

================================================================



PA5 is shared by three sensors:

&#x20; - DHT11/22 DATA

&#x20; - RFID SCK (SPI clock)

&#x20; - DS18B20 DATA



Rule: plug only ONE of these three at a time.

When testing DHT or DS18B20: RFID SS (PA15) is HIGH by default

so SPI bus is idle and won't interfere.

When testing RFID: physically unplug DHT/DS18B20 from PA5.



PA6 and PA7 are shared by multiple analog sensors — same rule,

plug only one at a time into each slot.



================================================================

HOW TO USE

================================================================



1\. Power on → splash screen shows

2\. Use UP/DOWN to scroll through all 17 sensors

3\. Press SELECT or TEST to see wiring hint for that sensor

4\. Wire your sensor according to the hint

5\. Press TEST to take a reading — result shows on OLED

6\. Reading auto-refreshes every 600ms

7\. Press BACK to return to sensor list



================================================================

MENU FLOW

================================================================



&#x20; \[Sensor List] → SELECT/TEST → \[Wiring Hint] → TEST → \[Live Result]

&#x20;      ↑                              ↓ BACK        ↓ BACK

&#x20;      └──────────────────────────────────────────────┘



================================================================



