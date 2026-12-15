#include "charge.h"
#include <driver/gpio.h>
#include <time.h>
#include "battlife.h"
#include "pins.h"
#include "settings.h"

static const gpio_num_t kUsbSense = GPIO_NUM_44;  // U0RXD
static const float kChargeMa = 333.0f;            // TP4054-type charger, 3 k PROG resistor

RTC_DATA_ATTR static uint32_t rtcUsbSince = 0;    // UTC time USB power was first seen
RTC_DATA_ATTR static bool rtcFullMarked = false;
RTC_DATA_ATTR static bool rtcLed = false;

bool usbPowered() {
  // GPIO 44 is the UART RX pin; its input stays readable while Serial runs
  int high = 0;
  for (int i = 0; i < 5; i++) {
    high += gpio_get_level(kUsbSense);
    delayMicroseconds(200);
  }
  return high >= 3;
}

bool chargeUpdate() {
  bool usb = usbPowered();
  uint32_t now = time(nullptr);
  bool timeOk = now > 1700000000u;
  if (usb) {
    if (!rtcUsbSince && timeOk) rtcUsbSince = now;
    uint32_t fullSecs = (uint32_t)(settings.battMah / kChargeMa * 3600.0f * 1.15f);
    bool full = rtcUsbSince && timeOk && now - rtcUsbSince >= fullSecs;
    if (full && !rtcFullMarked) {
      battlifeMarkCharged();
      rtcFullMarked = true;
      Serial.println("[charge] should be full now: LED off, battery estimate reset");
    }
    rtcLed = !full;
    if (rtcUsbSince && timeOk)
      Serial.printf("[charge] USB power for %u min (full after ~%u min)\n",
                    (unsigned)((now - rtcUsbSince) / 60), (unsigned)(fullSecs / 60));
    else
      Serial.println("[charge] USB power");
  } else {
    if (rtcUsbSince) Serial.println("[charge] USB unplugged");
    rtcUsbSince = 0;
    rtcFullMarked = false;
    rtcLed = false;
  }
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, rtcLed ? HIGH : LOW);
  return usb;
}

bool chargeLedOn() { return rtcLed; }
