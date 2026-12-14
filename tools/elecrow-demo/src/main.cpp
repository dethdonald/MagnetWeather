// Elecrow's own "2.13_Global_refresh" demo, unchanged except for serial progress lines.
// Used only as a known-good test: if this can't refresh the screen either, the
// problem is the hardware (panel / ribbon), not the Weather Magnet firmware.
#include <Arduino.h>
#include "EPD.h"
#include "Pic.h"

extern uint8_t ImageBW[ALLSCREEN_BYTES];
static void clear_all();

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[elecrow-demo] start");
  pinMode(7, OUTPUT);
  digitalWrite(7, HIGH);

  Serial.println("[elecrow-demo] EPD_Init (hangs here if the panel never stops being busy)");
  EPD_Init();
  Serial.println("[elecrow-demo] init done, full refresh to white");
  EPD_ALL_Fill(WHITE);
  EPD_Update();
  EPD_Clear_R26H();
  Serial.println("[elecrow-demo] white done, drawing picture");
  EPD_ShowPicture(0, 0, 248, 122, gImage_black_ground, BLACK);
  EPD_DisplayImage(ImageBW);
  EPD_PartUpdate();
  EPD_Sleep();
  Serial.println("[elecrow-demo] picture done - screen should show Elecrow's image; clearing in 5 s");
  delay(5000);
  clear_all();
  Serial.println("[elecrow-demo] finished");
}

void loop() {}

static void clear_all() {
  EPD_Init();
  EPD_ALL_Fill(WHITE);
  EPD_Update();
  EPD_Clear_R26H();
  EPD_Sleep();
}
