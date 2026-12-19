#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Holidays: on the day, the top bar shows a line of text ("Happy Thanksgiving!").
// Standard US holidays are built in (each can be switched off or given its own text),
// and you can add your own yearly dates. Edited on the setup page's Holidays page,
// stored as JSON in NVS. A remote message or the charge warning takes the bar first.
static const size_t HOLIDAY_TEXT_MAX = 40;
static const size_t HOLIDAY_CUSTOM_MAX = 30;

void holidaysSetUtcOffset(int32_t seconds);   // local time = UTC + this
const char *holidayToday();                    // text for today, or nullptr
const char *holidayTodayId();                  // built-in holiday id for today (symbol), or nullptr
// Setup page "Try it": pretend today is y-m-d (y = 0 goes back to the real date)
void holidaysPreviewDate(int y, int m, int d);
bool holidaysPreviewing();
void holidaysToJson(JsonDocument &out);        // for GET /api/holidays
bool holidaysFromJson(JsonVariantConst list);  // POST /api/holidays; saves
