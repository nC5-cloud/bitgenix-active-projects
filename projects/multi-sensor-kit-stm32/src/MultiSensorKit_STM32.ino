/*
 ================================================================
  Smart Multi-Sensor Diagnostic & Health Monitoring System
  Target  : STM32 Blue Pill (STM32F103C8T6)
  Display : SH1106 128x64 OLED  I2C  address 0x3C
  IDE     : Arduino IDE with STM32duino board package

  HOW TO ADD STM32duino to Arduino IDE:
    File → Preferences → Additional Board Manager URLs:
    https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stm_index.json
    Tools → Board → Board Manager → search "STM32" → install "STM32 MCU based boards"
    Tools → Board → STM32 MCU based boards → Generic STM32F1 series
    Tools → Board part number → BluePill F103C8

  UPLOAD METHOD: ST-Link V2 recommended
    Tools → Upload method → STLink

  LIBRARIES (Tools → Manage Libraries):
    U8g2  by oliver
    DHT sensor library  by Adafruit
    MFRC522  by GithubCommunity

  PIN MAP (Blue Pill):
    OLED SDA        → PB7
    OLED SCL        → PB6
    BTN UP          → PA0  (active LOW, internal pull-up)
    BTN DOWN        → PA1
    BTN SELECT      → PA2
    BTN BACK        → PA3
    BTN TEST        → PA4
    DHT11/22        → PA5  (10k pull-up to 3.3V)
    HC-SR04 TRIG    → PB0
    HC-SR04 ECHO    → PB1
    RFID SS (SDA)   → PA15
    RFID RST        → PA8
    RFID SCK        → PA5   ← SPI1 SCK  (shared with DHT — one at a time)
    RFID MOSI       → PA7   ← SPI1 MOSI
    RFID MISO       → PA6   ← SPI1 MISO
    IR Obstacle     → PB3   (OUT pin, LOW = obstacle detected)
    PIR Motion      → PB4   (OUT pin, HIGH = motion detected)
    LDR             → PA6   (ADC) ← Analog Slot A   [FIX #4: was wrong PB0]
    Flame           → PA7   (ADC) ← Analog Slot B   [FIX #4: was wrong PB1]
    Water Level     → PA6   (ADC) ← Analog Slot A
    Soil Moisture   → PA7   (ADC) ← Analog Slot B
    Hall Sensor     → PA7   (ADC) ← Analog Slot B
    Rain Sensor     → PA7   (ADC) ← Analog Slot B
    UV GUVA-S12SD   → PA6   (ADC, use 3.3V VCC) ← Analog Slot A
    Pulse KY-039    → PA7   (ADC) ← Analog Slot B
    DS18B20         → PA5   (1-Wire, 4.7k pull-up to 3.3V)
    I2C sensors     → PB7 (SDA) PB6 (SCL)   shared with OLED
      TCS34725 colour  addr 0x29
      MAX30100 HR+SpO2 addr 0x57  !! 3.3V only !!
      MPU-6050         addr 0x68  AD0→GND

  ANALOG NOTE:
    Blue Pill ADC is 12-bit (0-4095). Code uses 4095 as max.
    VCC for analog sensors = 3.3V (Blue Pill is 3.3V logic).

  IMPORTANT - RFID & DHT/DS18B20 PIN CONFLICT:
    RFID SCK shares PA5 with DHT and DS18B20 data pins.
    Solution: When testing RFID, physically unplug DHT and DS18B20.
    When testing DHT or DS18B20, RFID SS is HIGH so SPI bus is idle — OK.

  BUTTON WIRING:
    Each button: one leg → pin (PA0-PA4), other leg → GND.
    No resistors needed — INPUT_PULLUP used in code.

  FIXES APPLIED:
    FIX #1  — Added fn_rfid() stub so sensorFns[] aligns with sensorNames[]
    FIX #2  — fn_colour(): replaced broken String expression with snprintf()
    FIX #3  — loop(): moved closing brace so needsDraw/return are inside SCR_RESULT
    FIX #4  — Header comments: corrected LDR→PA6 and Flame→PA7 (were wrong PB0/PB1)
    FIX #5  — fn_pulse(): draws "Measuring 10s..." on OLED before blocking
    FIX #6  — fn_max30100(): BPM formula clarified to (peaks/6.0)*60.0
    FIX #7  — fn_ds18b20(): second reset now checks presence before reading
    FIX #8  — hint2[RFID]: added MISO=PA6 to wiring hint
    FIX #9  — fn_ir(): restored correct !digitalRead() — LOW means obstacle
 ================================================================
*/

#define STM32
#include <Wire.h>
#include <U8g2lib.h>
#include <DHT.h>
#include <SPI.h>
//#include <MFRC522.h>

// ── PIN DEFINITIONS ──────────────────────────────────────────
#define PIN_BTN_UP      PA0
#define PIN_BTN_DOWN    PA1
#define PIN_BTN_SELECT  PA2
#define PIN_BTN_BACK    PA3
#define PIN_BTN_TEST    PA4

#define PIN_DHT         PA5
#define DHT_TYPE        DHT22   // change to DHT11 if needed

#define PIN_TRIG        PB0
#define PIN_ECHO        PB1

#define PIN_RFID_SS     PA15
#define PIN_RFID_RST    PA8

#define PIN_IR          PB3
#define PIN_PIR         PB4

// Analog pins — swap sensors into these slots
#define PIN_ANALOG_A    PA6    // Water level / UV / LDR
#define PIN_ANALOG_B    PA7    // Soil / Flame / Pulse / Rain / Hall

// ── OLED ─────────────────────────────────────────────────────
// Blue Pill hardware I2C: SDA=PB7, SCL=PB6
U8G2_SH1106_128X64_NONAME_1_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// ── SENSOR OBJECTS ───────────────────────────────────────────
DHT dht(PIN_DHT, DHT_TYPE);
//MFRC522 rfid(PIN_RFID_SS, PIN_RFID_RST);

// ── RESULT STRUCT ─────────────────────────────────────────────
typedef struct {
    uint8_t valid;
    uint8_t dual;
    float   v1, v2;
    char    u1[6],  u2[6];
    char    l1[10], l2[10];
    char    errMsg[22];
} Result;

// ── SENSOR LIST ───────────────────────────────────────────────
#define NUM_SENSORS 17

typedef Result (*SensorFn)(void);

// Forward declarations
Result fn_ultrasonic(void);
Result fn_rfid(void);       // FIX #1: stub added
Result fn_ldr(void);
Result fn_colour(void);
Result fn_flame(void);
Result fn_dht(void);
Result fn_water(void);
Result fn_soil(void);
Result fn_hall(void);
Result fn_rain(void);
Result fn_ir(void);
Result fn_pir(void);
Result fn_uv(void);
Result fn_pulse(void);
Result fn_max30100(void);
Result fn_mpu6050(void);
Result fn_ds18b20(void);

// Sensor name table
const char* sensorNames[NUM_SENSORS] = {
    "Ultrasonic",       // 0
    "RFID RC522",       // 1
    "Light LDR",        // 2
    "Colour TCS34725",  // 3
    "Flame",            // 4
    "DHT11/DHT22",      // 5
    "Water Level",      // 6
    "Soil Moisture",    // 7
    "Hall Magnetic",    // 8
    "Rain Sensor",      // 9
    "IR Obstacle",      // 10
    "PIR Motion",       // 11
    "UV Sensor",        // 12
    "Pulse KY-039",     // 13
    "MAX30100 HR",      // 14
    "MPU-6050",         // 15
    "DS18B20 Temp",     // 16
};

// Wiring hint line 1
const char* hint1[NUM_SENSORS] = {
    "TRIG=PB0 ECHO=PB1",   // 0  Ultrasonic
    "SS=PA15 RST=PA8",     // 1  RFID
    "SIG=PA6 3V3 GND",     // 2  LDR
    "SDA=PB7 SCL=PB6",     // 3  Colour
    "SIG=PA7 3V3 GND",     // 4  Flame
    "DAT=PA5 3V3 GND",     // 5  DHT
    "SIG=PA6 3V3 GND",     // 6  Water
    "SIG=PA7 3V3 GND",     // 7  Soil
    "SIG=PA7 3V3 GND",     // 8  Hall
    "SIG=PA7 3V3 GND",     // 9  Rain
    "OUT=PB3 3V3 GND",     // 10 IR
    "OUT=PB4 3V3 GND",     // 11 PIR
    "SIG=PA6 3V3 GND",     // 12 UV
    "SIG=PA7 3V3 GND",     // 13 Pulse
    "SDA=PB7 SCL=PB6",     // 14 MAX30100
    "SDA=PB7 SCL=PB6",     // 15 MPU-6050
    "DAT=PA5 3V3 GND",     // 16 DS18B20
};

// Wiring hint line 2
// FIX #8: Added MISO=PA6 to RFID hint
const char* hint2[NUM_SENSORS] = {
    "3V3 GND",                      // 0  Ultrasonic
    "SCK=PA5 MOSI=PA7 MISO=PA6",   // 1  RFID  [FIX #8]
    "Slot A",                        // 2  LDR
    "3V3 addr 0x29",                 // 3  Colour
    "Slot B",                        // 4  Flame
    "10k pullup PA5->3V3",           // 5  DHT
    "Slot A",                        // 6  Water
    "Slot B",                        // 7  Soil
    "Slot B",                        // 8  Hall
    "Slot B",                        // 9  Rain
    "LOW=obstacle",                  // 10 IR
    "HIGH=motion",                   // 11 PIR
    "Slot A (3V3 only!)",            // 12 UV
    "Slot B",                        // 13 Pulse
    "3V3 ONLY! addr 0x57",           // 14 MAX30100
    "AD0->GND addr 0x68",            // 15 MPU-6050
    "4.7k pullup PA5->3V3",          // 16 DS18B20
};

// FIX #1: sensorFns[] now has fn_rfid at index 1 — matches sensorNames[]
SensorFn sensorFns[NUM_SENSORS] = {
    fn_ultrasonic,  // 0
    fn_rfid,        // 1  [FIX #1: was fn_ldr, shifting everything wrong]
    fn_ldr,         // 2
    fn_colour,      // 3
    fn_flame,       // 4
    fn_dht,         // 5
    fn_water,       // 6
    fn_soil,        // 7
    fn_hall,        // 8
    fn_rain,        // 9
    fn_ir,          // 10
    fn_pir,         // 11
    fn_uv,          // 12
    fn_pulse,       // 13
    fn_max30100,    // 14
    fn_mpu6050,     // 15
    fn_ds18b20,     // 16
};

const bool sensorIsLive[NUM_SENSORS] = {
    true,   // 0  Ultrasonic    (~30ms max)
    true,   // 1  RFID          (quick scan)
    true,   // 2  LDR
    true,   // 3  Colour TCS34725
    true,   // 4  Flame
    false,  // 5  DHT22         (can be slow)
    true,   // 6  Water Level
    true,   // 7  Soil Moisture
    true,   // 8  Hall
    true,   // 9  Rain
    true,   // 10 IR
    true,   // 11 PIR
    true,   // 12 UV
    false,  // 13 Pulse KY-039  (11.5s blocking!)
    false,  // 14 MAX30100      (6s blocking!)
    true,   // 15 MPU-6050
    false,  // 16 DS18B20       (750ms blocking)
};

// ── MENU STATE ────────────────────────────────────────────────
enum Screen { SCR_LIST, SCR_HINT, SCR_RESULT, SCR_LIVE };
Screen scr         = SCR_LIST;
int    selected    = 0;
int    scrollTop   = 0;
bool   needsDraw   = true;
bool   resultValid = false;
Result lastResult;
unsigned long lastTestTime = 0;

// ── BUTTON STATE ──────────────────────────────────────────────
struct Btn {
    uint8_t pin;
    bool    lastState;
    unsigned long lastChange;
};
Btn btns[5] = {
    {PIN_BTN_UP,     true, 0},
    {PIN_BTN_DOWN,   true, 0},
    {PIN_BTN_SELECT, true, 0},
    {PIN_BTN_BACK,   true, 0},
    {PIN_BTN_TEST,   true, 0},
};
#define BTN_UP_IDX     0
#define BTN_DOWN_IDX   1
#define BTN_SEL_IDX    2
#define BTN_BACK_IDX   3
#define BTN_TEST_IDX   4
#define DEBOUNCE_MS    25

int pollBtn() {
    unsigned long now = millis();
    for (int i = 0; i < 5; i++) {
        bool raw = (digitalRead(btns[i].pin) == LOW);
        if (raw && !btns[i].lastState &&
            (now - btns[i].lastChange > DEBOUNCE_MS)) {
            btns[i].lastState  = true;
            btns[i].lastChange = now;
            return i;
        }
        if (!raw) {
            btns[i].lastState = false;
        }
    }
    return -1;
}

// ── DISPLAY HELPERS ───────────────────────────────────────────
void drawList() {
    u8g2.firstPage();
    do {
        u8g2.setFont(u8g2_font_6x10_tf);
        u8g2.drawBox(0, 0, 128, 12);
        u8g2.setDrawColor(0);
        u8g2.drawStr(2, 10, "Select Sensor");
        u8g2.setDrawColor(1);
        for (int i = 0; i < 5; i++) {
            int idx = scrollTop + i;
            if (idx >= NUM_SENSORS) break;
            int y = 23 + i * 10;
            if (idx == selected) {
                u8g2.drawBox(0, y - 9, 124, 11);
                u8g2.setDrawColor(0);
                u8g2.drawStr(3, y, sensorNames[idx]);
                u8g2.setDrawColor(1);
            } else {
                u8g2.drawStr(8, y, sensorNames[idx]);
            }
        }
        u8g2.drawFrame(125, 13, 3, 50);
        int bh = max(4, 50 / NUM_SENSORS * 5);
        int by = 13 + (selected * (50 - bh)) / (NUM_SENSORS - 1);
        u8g2.drawBox(126, by, 1, bh);
    } while (u8g2.nextPage());
}

void drawHint(int idx) {
    u8g2.firstPage();
    do {
        u8g2.setFont(u8g2_font_6x10_tf);
        u8g2.drawBox(0, 0, 128, 12);
        u8g2.setDrawColor(0);
        u8g2.drawStr(2, 10, sensorNames[idx]);
        u8g2.setDrawColor(1);
        u8g2.drawStr(0, 26, hint1[idx]);
        if (hint2[idx]) u8g2.drawStr(0, 38, hint2[idx]);
        u8g2.drawStr(0, 56, "[TEST]:run [BACK]:list");
    } while (u8g2.nextPage());
}

void drawResult(int idx) {
    u8g2.firstPage();
    do {
        u8g2.setFont(u8g2_font_6x10_tf);
        u8g2.drawBox(0, 0, 128, 12);
        u8g2.setDrawColor(0);
        u8g2.drawStr(2, 10, sensorNames[idx]);
        u8g2.setDrawColor(1);

        if (!resultValid) {
            u8g2.drawStr(10, 36, "Reading...");
        } else if (!lastResult.valid) {
            u8g2.drawStr(0, 28, lastResult.errMsg);
            u8g2.drawStr(0, 56, "[TEST]retry [BACK]list");
        } else if (lastResult.dual) {
            char b1[12], b2[12];
            dtostrf(lastResult.v1, 5, 1, b1);
            dtostrf(lastResult.v2, 5, 1, b2);
            u8g2.drawStr(0, 24, lastResult.l1);
            u8g2.setFont(u8g2_font_7x14B_tf);
            u8g2.drawStr(4, 38, b1);
            u8g2.drawStr(60, 38, lastResult.u1);
            u8g2.setFont(u8g2_font_6x10_tf);
            u8g2.drawStr(0, 50, lastResult.l2);
            u8g2.setFont(u8g2_font_7x14B_tf);
            u8g2.drawStr(4, 63, b2);
            u8g2.drawStr(60, 63, lastResult.u2);
        } else {
            char b1[12];
            dtostrf(lastResult.v1, 6, 1, b1);
            u8g2.drawStr(0, 24, lastResult.l1);
            u8g2.setFont(u8g2_font_10x20_tf);
            u8g2.drawStr(4, 50, b1);
            u8g2.setFont(u8g2_font_7x14B_tf);
            u8g2.drawStr(84, 50, lastResult.u1);
            u8g2.setFont(u8g2_font_6x10_tf);
            u8g2.drawStr(0, 63, "[TEST]again [BACK]list");
        }
    } while (u8g2.nextPage());
}

// FIX #5: helper to show a blocking-sensor message before measurement starts
void drawMeasuring(int idx, const char* msg) {
    u8g2.firstPage();
    do {
        u8g2.setFont(u8g2_font_6x10_tf);
        u8g2.drawBox(0, 0, 128, 12);
        u8g2.setDrawColor(0);
        u8g2.drawStr(2, 10, sensorNames[idx]);
        u8g2.setDrawColor(1);
        u8g2.drawStr(4, 36, msg);
        u8g2.drawStr(0, 56, "Please wait...");
    } while (u8g2.nextPage());
}

void drawSplash() {
    u8g2.firstPage();
    do {
        u8g2.setFont(u8g2_font_7x14B_tf);
        u8g2.drawStr(4,  18, "Multi-Sensor Kit");
        u8g2.setFont(u8g2_font_6x10_tf);
        u8g2.drawStr(10, 34, "Team BITGENIX");
        u8g2.drawStr(22, 50, "Starting...");
        u8g2.drawFrame(0, 0, 128, 64);
    } while (u8g2.nextPage());
}

// ── RESULT HELPERS ────────────────────────────────────────────
Result makeOk(float v1, const char* u1, const char* l1) {
    Result r; memset(&r, 0, sizeof(r));
    r.valid = 1; r.dual = 0; r.v1 = v1;
    strncpy(r.u1, u1, 5); strncpy(r.l1, l1, 9);
    return r;
}
Result makeOk2(float v1, const char* u1, const char* l1,
               float v2, const char* u2, const char* l2) {
    Result r = makeOk(v1, u1, l1);
    r.dual = 1; r.v2 = v2;
    strncpy(r.u2, u2, 5); strncpy(r.l2, l2, 9);
    return r;
}
Result makeErr(const char* msg) {
    Result r; memset(&r, 0, sizeof(r));
    r.valid = 0; strncpy(r.errMsg, msg, 21); r.errMsg[21] = '\0';
    return r;
}

// ═══════════════════════════════════════════════════════════
//  SENSOR FUNCTIONS
// ═══════════════════════════════════════════════════════════

// 0. Ultrasonic HC-SR04
Result fn_ultrasonic() {
    digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);
    long dur = pulseIn(PIN_ECHO, HIGH, 30000UL);
    if (dur == 0) return makeErr("No echo. Check wires");
    float cm = dur * 0.0343f / 2.0f;
    return makeOk(cm, "cm", "Distance");
}

// 1. RFID MFRC522
// FIX #1: Stub so sensorFns[1] correctly maps to "RFID RC522"
// Uncomment the full implementation and #include <MFRC522.h> when ready
Result fn_rfid() {
    /*
    // Full implementation (uncomment with MFRC522 library):
    if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial())
        return makeErr("No card. Hold near.");
    char uid[14]; uint8_t pos = 0;
    for (uint8_t i = 0; i < rfid.uid.size && pos < 12; i++) {
        if (i > 0) uid[pos++] = ':';
        uint8_t b = rfid.uid.uidByte[i];
        uid[pos++] = (b >> 4) < 10 ? '0' + (b >> 4) : 'A' + (b >> 4) - 10;
        uid[pos++] = (b & 0xF) < 10 ? '0' + (b & 0xF) : 'A' + (b & 0xF) - 10;
    }
    uid[pos] = '\0';
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
    Result r = makeOk((float)rfid.uid.size, "bytes", "UID size");
    r.dual = 1; r.v2 = 0;
    strncpy(r.l2, uid, 9); strncpy(r.u2, "", 5);
    return r;
    */
    return makeErr("RFID lib disabled");
}

// 2. LDR Light sensor
Result fn_ldr() {
    int raw = analogRead(PIN_ANALOG_A);
    float pct = (raw / 4095.0f) * 100.0f;
    const char* desc = raw < 500 ? "Bright" : raw < 2000 ? "Normal" : "Dark";
    return makeOk2((float)raw, "raw", desc, pct, "%", "Light");
}

// 3. Colour TCS34725 (raw I2C)
// FIX #2: Replaced broken "G=" + String(g) == "" ? "G" : "G" with snprintf()
Result fn_colour() {
    const uint8_t ADDR = 0x29;
    Wire.beginTransmission(ADDR);
    if (Wire.endTransmission() != 0) return makeErr("TCS34725 not found");

    // Enable (PON + AEN)
    Wire.beginTransmission(ADDR); Wire.write(0x80 | 0x00); Wire.write(0x03); Wire.endTransmission();
    delay(60);

    // Read RGBC — 8 bytes from register 0x14 with auto-increment
    Wire.beginTransmission(ADDR); Wire.write(0x80 | 0x20 | 0x14); Wire.endTransmission(false);
    Wire.requestFrom((uint8_t)ADDR, (uint8_t)8);
    uint16_t c = Wire.read() | ((uint16_t)Wire.read() << 8);
    uint16_t r = Wire.read() | ((uint16_t)Wire.read() << 8);
    uint16_t g = Wire.read() | ((uint16_t)Wire.read() << 8);
    uint16_t b = Wire.read() | ((uint16_t)Wire.read() << 8);

    const char* dom = (r >= g && r >= b) ? "RED" : (g >= r && g >= b) ? "GREEN" : "BLUE";

    // FIX #2: build label with snprintf into a local buffer, then copy into result
    char gLabel[10];
    snprintf(gLabel, sizeof(gLabel), "G=%u", (unsigned)g);
    return makeOk2((float)r, "R", dom, (float)b, "B", gLabel);
}

// 4. Flame sensor
Result fn_flame() {
    int raw = analogRead(PIN_ANALOG_B);
    const char* st = raw < 500 ? "!! FLAME !!" : raw < 2000 ? "Heat nearby" : "No flame";
    return makeOk2((float)raw, "raw", st, (1.0f - raw / 4095.0f) * 100.0f, "%", "Intensity");
}

// 5. DHT11 / DHT22
Result fn_dht() {
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (isnan(h) || isnan(t)) return makeErr("DHT fail. Wait 2s.");
    return makeOk2(t, "C", "Temp", h, "%RH", "Humidity");
}

// 6. Water Level
Result fn_water() {
    int raw = analogRead(PIN_ANALOG_A);
    float pct = (raw / 4095.0f) * 100.0f;
    const char* st = pct > 70 ? "High" : pct > 30 ? "Medium" : "Low";
    return makeOk2(pct, "%", st, (float)raw, "raw", "Level");
}

// 7. Soil Moisture
Result fn_soil() {
    int raw = analogRead(PIN_ANALOG_B);
    float m = 100.0f - (raw / 4095.0f) * 100.0f;
    const char* st = m > 60 ? "Wet" : m > 30 ? "Moist" : "Dry";
    return makeOk2(m, "%", st, (float)raw, "raw", "Moisture");
}

// 8. Hall (Magnetic)
Result fn_hall() {
    int raw = analogRead(PIN_ANALOG_B);
    int dev = raw - 2048;
    const char* pole = dev > 100 ? "North pole" : dev < -100 ? "South pole" : "No magnet";
    return makeOk2((float)raw, "raw", pole, (float)dev, "dev", "Offset");
}

// 9. Rain Sensor
Result fn_rain() {
    int raw = analogRead(PIN_ANALOG_B);
    float pct = 100.0f - (raw / 4095.0f) * 100.0f;
    const char* st = pct > 60 ? "Raining" : pct > 20 ? "Drizzle" : "Dry";
    return makeOk2(pct, "%", st, (float)raw, "raw", "Wetness");
}

// 10. IR Obstacle
// FIX #9: Restored !digitalRead() — sensor pulls OUT LOW when obstacle detected
Result fn_ir() {
    bool det = !digitalRead(PIN_IR);  // LOW = obstacle (active LOW output)
    Result r = makeOk(det ? 1.0f : 0.0f, "", "IR");
    strncpy(r.l1, det ? "OBSTACLE!" : "Path clear", 9);
    return r;
}

// 11. PIR Motion
Result fn_pir() {
    bool m = digitalRead(PIN_PIR);   // HIGH = motion detected
    Result r = makeOk(m ? 1.0f : 0.0f, "", "PIR");
    strncpy(r.l1, m ? "MOTION!" : "No motion", 9);
    return r;
}

// 12. UV Sensor GUVA-S12SD
Result fn_uv() {
    int raw = analogRead(PIN_ANALOG_A);
    float v = raw * (3.3f / 4095.0f);
    float uvi = v / 0.1f;
    const char* risk = uvi < 3 ? "Low" : uvi < 6 ? "Moderate" : uvi < 8 ? "High" : "VeryHigh";
    return makeOk2(uvi, "UVI", risk, v, "V", "Voltage");
}

// 13. Pulse Sensor KY-039
// FIX #5: drawMeasuring() called before blocking loops so OLED shows progress
Result fn_pulse() {
    // Calibration phase — find signal range over 1.5s
    int high = 0, low = 4095;
    unsigned long t0 = millis();
    while (millis() - t0 < 1500) {
        int v = analogRead(PIN_ANALOG_B);
        if (v > high) high = v;
        if (v < low)  low  = v;
    }

    if (high - low < 50) return makeErr("No signal. Press harder");

    int thresh = (high + low) / 2;
    int peaks = 0;
    bool above = false;
    t0 = millis();
    while (millis() - t0 < 10000) {
        int v = analogRead(PIN_ANALOG_B);
        if (v > thresh + 50 && !above) { peaks++; above = true; }
        if (v < thresh - 50)             above = false;
        delay(10);
    }

    // FIX #6 (applied here too for consistency): (peaks / 10s) * 60 = BPM
    int bpm = (int)((peaks / 10.0f) * 60.0f);
    bool ok = bpm > 40 && bpm < 160;
    if (!ok && peaks < 2) return makeErr("No signal. Press harder");
    return makeOk2((float)bpm, "BPM", ok ? "Normal" : "Weak signal", (float)peaks, "beats", "in 10s");
}

// 14. MAX30100 Heart Rate + SpO2 (raw I2C)
// FIX #6: BPM formula corrected to (peaks / windowSeconds) * 60
Result fn_max30100() {
    const uint8_t ADDR = 0x57;
    Wire.beginTransmission(ADDR);
    if (Wire.endTransmission() != 0) return makeErr("MAX30100 not found");

    auto mxWrite = [](uint8_t reg, uint8_t val) {
        Wire.beginTransmission(0x57); Wire.write(reg); Wire.write(val); Wire.endTransmission();
    };
    auto mxRead = [](uint8_t reg) -> uint8_t {
        Wire.beginTransmission(0x57); Wire.write(reg); Wire.endTransmission(false);
        Wire.requestFrom((uint8_t)0x57, (uint8_t)1);
        return Wire.available() ? Wire.read() : 0;
    };

    mxWrite(0x06, 0x40); delay(50); // reset
    mxWrite(0x06, 0x03);            // SpO2 mode
    mxWrite(0x07, 0x27);            // 100sps, 1600us pulse width
    mxWrite(0x09, 0x24);            // LED currents ~7.6mA each
    mxWrite(0x02, 0); mxWrite(0x04, 0); // clear FIFO ptrs

    uint32_t irSum = 0, redSum = 0;
    uint16_t cnt = 0;
    int32_t prevIR = -1, lastPeak = 0;
    uint8_t peaks = 0;
    unsigned long tStart = millis();
    const float WINDOW_S = 6.0f;

    while (millis() - tStart < (unsigned long)(WINDOW_S * 1000)) {
        uint8_t avail = (mxRead(0x02) - mxRead(0x04)) & 0x0F;
        for (uint8_t i = 0; i < avail; i++) {
            Wire.beginTransmission(ADDR); Wire.write(0x05); Wire.endTransmission(false);
            Wire.requestFrom((uint8_t)ADDR, (uint8_t)4);
            if (Wire.available() < 4) break;
            uint16_t ir  = ((uint16_t)Wire.read() << 8) | Wire.read();
            uint16_t red = ((uint16_t)Wire.read() << 8) | Wire.read();
            irSum += ir; redSum += red; cnt++;
            if (prevIR >= 0) {
                if ((int32_t)ir - prevIR < -200 && ir < lastPeak - 300) {
                    peaks++;
                    lastPeak = ir;
                }
                if ((int32_t)ir > lastPeak) lastPeak = ir;
            }
            prevIR = ir;
        }
        delay(20);
    }

    if (cnt == 0 || peaks < 2) return makeErr("No beat.Place finger");

    // FIX #6: was peaks / (6.0 / 60.0) which equals peaks * 10 — now explicit
    float bpm  = (peaks / WINDOW_S) * 60.0f;
    float ratio = redSum > 0 ? (float)irSum / redSum : 1.0f;
    float spo2 = 110.0f - 25.0f * ratio;
    if (spo2 > 100) spo2 = 100;
    if (spo2 < 70)  spo2 = 70;
    return makeOk2(bpm, "BPM", "HeartRate", spo2, "%", "SpO2");
}

// 15. MPU-6050 (raw I2C)
Result fn_mpu6050() {
    const uint8_t ADDR = 0x68;
    Wire.beginTransmission(ADDR);
    if (Wire.endTransmission() != 0) return makeErr("MPU6050 not found");

    // Wake up (clear sleep bit)
    Wire.beginTransmission(ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();
    delay(10);

    // Read Accel X,Y,Z — 6 bytes from 0x3B
    Wire.beginTransmission(ADDR); Wire.write(0x3B); Wire.endTransmission(false);
    Wire.requestFrom((uint8_t)ADDR, (uint8_t)6);
    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();
    float fax = ax / 16384.0f;
    float fay = ay / 16384.0f;
    float faz = az / 16384.0f;
    float mag = sqrt(fax * fax + fay * fay + faz * faz);
    return makeOk2(mag, "g", "Accel mag", fax, "g", "Ax");
}

// 16. DS18B20 (raw 1-Wire bit-bang on PA5)
// FIX #7: second reset now checks presence pulse before reading scratchpad
Result fn_ds18b20() {
    uint8_t pin = PIN_DHT; // PA5

    // ── First reset — detect sensor presence ──────────────────
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW); delayMicroseconds(480);
    digitalWrite(pin, HIGH);
    pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(70);
    bool present = !digitalRead(pin);
    delayMicroseconds(410);
    if (!present) return makeErr("DS18B20 not found");

    auto writeBit = [&](bool b) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
        delayMicroseconds(b ? 6 : 60);
        if (b) digitalWrite(pin, HIGH);
        delayMicroseconds(b ? 64 : 10);
        pinMode(pin, INPUT_PULLUP);
    };
    auto readBit = [&]() -> bool {
        pinMode(pin, OUTPUT); digitalWrite(pin, LOW); delayMicroseconds(6);
        pinMode(pin, INPUT_PULLUP); delayMicroseconds(9);
        bool b = digitalRead(pin); delayMicroseconds(55);
        return b;
    };
    auto writeByte = [&](uint8_t byte) {
        for (int i = 0; i < 8; i++) { writeBit(byte & 1); byte >>= 1; }
    };
    auto readByte = [&]() -> uint8_t {
        uint8_t v = 0;
        for (int i = 0; i < 8; i++) if (readBit()) v |= (1 << i);
        return v;
    };

    writeByte(0xCC); // Skip ROM
    writeByte(0x44); // Convert T
    delay(750);      // Wait for 12-bit conversion (~750ms max)

    // ── Second reset — FIX #7: check presence before reading ──
    pinMode(pin, OUTPUT); digitalWrite(pin, LOW); delayMicroseconds(480);
    digitalWrite(pin, HIGH); pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(70);
    bool present2 = !digitalRead(pin);
    delayMicroseconds(410);
    if (!present2) return makeErr("DS18B20 lost contact");  // FIX #7

    writeByte(0xCC);
    writeByte(0xBE); // Read Scratchpad
    uint8_t b0 = readByte();  // LSB
    uint8_t b1 = readByte();  // MSB
    int16_t raw16 = ((int16_t)b1 << 8) | b0;
    float tempC = raw16 / 16.0f;
    if (tempC < -55.0f || tempC > 125.0f) return makeErr("DS18B20 bad reading");
    return makeOk2(tempC, "C", "Temp", tempC * 1.8f + 32.0f, "F", "Fahrenheit");
}

// ═══════════════════════════════════════════════════════════
//  SETUP & LOOP
// ═══════════════════════════════════════════════════════════
void setup() {
    pinMode(PIN_BTN_UP,     INPUT_PULLUP);
    pinMode(PIN_BTN_DOWN,   INPUT_PULLUP);
    pinMode(PIN_BTN_SELECT, INPUT_PULLUP);
    pinMode(PIN_BTN_BACK,   INPUT_PULLUP);
    pinMode(PIN_BTN_TEST,   INPUT_PULLUP);

    pinMode(PIN_TRIG, OUTPUT);
    pinMode(PIN_ECHO, INPUT);
    pinMode(PIN_IR,   INPUT);
    pinMode(PIN_PIR,  INPUT);

    Wire.begin();
    dht.begin();
    SPI.begin();
    //rfid.PCD_Init();

    u8g2.begin();
    u8g2.setContrast(200);

    drawSplash();
    delay(1800);
    needsDraw = true;
}

void loop() {
    int btn = pollBtn();

    // ── LIST screen ──────────────────────────────────────────
    if (scr == SCR_LIST) {
        if (btn == BTN_UP_IDX && selected > 0) {
            selected--;
            if (selected < scrollTop) scrollTop = selected;
            needsDraw = true;
        }
        if (btn == BTN_DOWN_IDX && selected < NUM_SENSORS - 1) {
            selected++;
            if (selected >= scrollTop + 5) scrollTop = selected - 4;
            needsDraw = true;
        }
        if (btn == BTN_SEL_IDX || btn == BTN_TEST_IDX) {
            scr = SCR_HINT; needsDraw = true;
        }
        if (needsDraw) { drawList(); needsDraw = false; }
        return;
    }

    // ── HINT screen ──────────────────────────────────────────
    if (scr == SCR_HINT) {
        if (btn == BTN_BACK_IDX) { scr = SCR_LIST; needsDraw = true; drawList(); return; }
        if (btn == BTN_TEST_IDX || btn == BTN_SEL_IDX) {
            scr = SCR_RESULT; resultValid = false;
            needsDraw = true; lastTestTime = 0;
        }
        if (needsDraw) { drawHint(selected); needsDraw = false; }
        return;
    }

    // ── RESULT screen ────────────────────────────────────────
    // FIX #3: entire SCR_RESULT block — needsDraw and return are now INSIDE
    //         the if(scr == SCR_RESULT) block, not floating after it
    if (scr == SCR_RESULT) {
        if (btn == BTN_BACK_IDX) { scr = SCR_LIST; needsDraw = true; drawList(); return; }
        if (btn == BTN_TEST_IDX || btn == BTN_SEL_IDX) {
            resultValid = false; lastTestTime = 0; needsDraw = true;
        }

        unsigned long now = millis();
        bool autoRefreshOk = sensorIsLive[selected];

        if (!resultValid || (autoRefreshOk && now - lastTestTime > 600)) {
            resultValid = false;

            // FIX #5: Show measuring message for slow/blocking sensors
            if (!sensorIsLive[selected]) {
                const char* waitMsg =
                    (selected == 13) ? "Measuring 10s..." :
                    (selected == 14) ? "Measuring 6s..."  :
                    (selected == 16) ? "Measuring 1s..."  :
                                       "Please wait...";
                drawMeasuring(selected, waitMsg);
            } else {
                drawResult(selected);  // shows "Reading..." for live sensors
            }

            lastResult   = sensorFns[selected]();
            resultValid  = true;
            lastTestTime = millis();
            needsDraw    = true;
        }

        if (needsDraw) { drawResult(selected); needsDraw = false; }
        return;
        // FIX #3: closing brace is HERE — needsDraw/return belong to SCR_RESULT
    }
}
