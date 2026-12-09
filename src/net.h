#pragma once
#include <Arduino.h>

// Connects in station mode using the saved credentials. Uses the cached
// BSSID/channel from the last good connection first (much faster = less battery).
bool wifiConnect(uint32_t timeoutMs);
void wifiOff();
String apName();  // "WeatherMagnet-1A2B"
