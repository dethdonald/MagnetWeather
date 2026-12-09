#pragma once
// Elecrow CrowPanel ESP32-S3 2.13" E-Paper HMI (DIE01021S)
// Pin map taken from Elecrow's schematic and factory firmware.

// E-paper (SSD1680, 122x250)
#define PIN_EPD_SCK    12
#define PIN_EPD_MOSI   11
#define PIN_EPD_CS     14
#define PIN_EPD_DC     13
#define PIN_EPD_RST    10
#define PIN_EPD_BUSY    9
#define PIN_EPD_POWER   7   // HIGH = display powered

// Buttons (active LOW, external pull-ups on the board)
#define PIN_BTN_MENU    2   // faces the battery inside the case - not used
#define PIN_BTN_EXIT    1
#define PIN_BTN_UP      6   // rotary wheel up
#define PIN_BTN_DOWN    4   // rotary wheel down
#define PIN_BTN_OK      5   // rotary wheel press

// The only button reachable in the case is the side wheel: its press wakes the
// magnet (short press = refresh now, hold 10 s = setup mode).
#define PIN_BTN_WAKE    PIN_BTN_OK

#define PIN_LED        19   // power LED, HIGH = on

// GPIO_D 4-pin connector: GND, 3V3, IO41, IO40 -> I2C for AHT20 + MAX17048
#define PIN_I2C_SDA    41
#define PIN_I2C_SCL    40
