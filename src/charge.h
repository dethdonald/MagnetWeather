#pragma once
#include <Arduino.h>

// USB power detection and the charge LED.
//
// The board has no charge-status pin, but its USB-serial chip (CH340K) is powered from
// USB: with a cable plugged in it holds its TX line high, which reaches the ESP32's
// RX pin (GPIO 44) through a level shifter. Unplugged, the shifter pulls GPIO 44 low.
//
// The LED is on while USB power is present, until the battery should be full
// (capacity / 333 mA charge current, plus margin). Then the LED goes off and the
// battery estimate is reset as if "I just charged the battery" was pressed.
bool usbPowered();
// Call once per wake: updates the LED and the charging timer. Returns USB present.
bool chargeUpdate();
bool chargeLedOn();  // what the LED should show while asleep
