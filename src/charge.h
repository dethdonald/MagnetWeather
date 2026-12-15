#pragma once
#include <Arduino.h>
#include "sensors.h"

// Charge LED. The board itself can't tell when it is charging (the charger's status
// pin isn't connected and USB power doesn't reach any readable pin), so this needs
// the optional MAX17048 battery gauge: it reports the charge rate, and the LED is
// on while that is positive and the battery is below 99 %. Without a gauge the
// LED stays off.
bool chargeUpdate(const BatteryReading &batt);  // call once per wake
bool chargeLedOn();                             // LED state to keep while asleep
