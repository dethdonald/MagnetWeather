#pragma once
#include <Arduino.h>
#include "sensors.h"

// Estimates how many days of battery are left so the screen can warn ahead of time.
//
// With a MAX17048 fuel gauge: uses the measured % and how fast it has been dropping.
// Without one: counts charge used (time awake on Wi-Fi + time asleep) against the
// battery capacity set on the setup page. The count resets when the board powers up
// from nothing (battery ran flat or was unplugged), when you press "I just charged
// the battery" on the setup page, or when you press the wheel while the warning shows.

struct BatteryEstimate {
  bool known = false;      // false until there is enough information
  float daysLeft = NAN;
  bool fromGauge = false;
  float percent = NAN;     // gauge % (or estimated % without a gauge)
};

void battlifeBegin();                       // call early in setup()
BatteryEstimate battlifeEstimate(const BatteryReading &gauge);
void battlifeMarkCharged();
void battlifeAccount(uint32_t awakeMs, uint32_t sleepSeconds);  // call right before sleeping
void battlifePersist(bool force);           // save to flash (daily, or before a restart)
