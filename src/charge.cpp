#include "charge.h"
#include "pins.h"

RTC_DATA_ATTR static bool rtcLed = false;

bool chargeUpdate(const BatteryReading &batt) {
  bool charging = batt.present && batt.charging && batt.percent < 99.0f;
  if (charging != rtcLed) Serial.printf("[charge] LED %s\n", charging ? "on (charging)" : "off");
  rtcLed = charging;
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, rtcLed ? HIGH : LOW);
  return charging;
}

bool chargeLedOn() { return rtcLed; }
