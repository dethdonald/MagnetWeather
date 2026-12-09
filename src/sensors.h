#pragma once
#include <Arduino.h>

struct IndoorReading {
  bool ok = false;
  float tempC = NAN;
  float humidity = NAN;
};

struct BatteryReading {
  bool present = false;   // MAX17048 found
  float percent = NAN;    // 0..100
  float volts = NAN;
  bool charging = false;  // based on the gauge's charge-rate register
};

void sensorsBegin();
IndoorReading readIndoor();
BatteryReading readBattery();
