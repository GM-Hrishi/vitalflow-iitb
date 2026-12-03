/*
 * VitalFlow TFT bring-up: standalone test for the ST7735S 1.8" display.
 * Does not touch the main firmware and needs no other module connected.
 *
 * Open Serial at 115200. Flash over the board's COM (UART bridge) port with
 * "USB CDC On Boot" = Disabled, the same settings as the main firmware.
 * Checklist and how to read the result: docs/TFT_BRINGUP.md
 *
 * Libraries: Adafruit ST7735 and ST7789 (1.11.0), Adafruit GFX (1.12.6).
 */
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

#define TFT_RST  6
#define TFT_DC   7
#define TFT_CS   10
#define TFT_MOSI 11
#define TFT_SCLK 12
// Set to a GPIO only if your module's LED/BL pin is wired to one. -1 means it is
// tied straight to 3V3.
#define TFT_BL   -1

const uint32_t VARIANT_MS = 3000;  // time on each init variant
const uint32_t COLOR_MS = VARIANT_MS / 4;

struct InitVariant {
  uint8_t tab;
  const char *name;
};
const InitVariant VARIANTS[] = {
  {INITR_BLACKTAB, "INITR_BLACKTAB"},
  {INITR_GREENTAB, "INITR_GREENTAB"},
  {INITR_REDTAB, "INITR_REDTAB"},
};

struct ColorStep {
  uint16_t color;
  const char *name;
};
const ColorStep COLORS[] = {
  {ST77XX_RED, "red"},
  {ST77XX_GREEN, "green"},
  {ST77XX_BLUE, "blue"},
  {ST77XX_WHITE, "white"},
};

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

void printPinMap() {
  Serial.println("\n=== VitalFlow TFT bring-up ===");
  Serial.printf("RST  = GPIO%d\n", TFT_RST);
  Serial.printf("DC   = GPIO%d\n", TFT_DC);
  Serial.printf("CS   = GPIO%d\n", TFT_CS);
  Serial.printf("MOSI = GPIO%d\n", TFT_MOSI);
  Serial.printf("SCLK = GPIO%d\n", TFT_SCLK);
  if (TFT_BL >= 0) {
    Serial.printf("BL   = GPIO%d (toggled)\n", TFT_BL);
  } else {
    Serial.println("BL   = not defined: wire LED/BL to 3V3");
  }
}

void toggleBacklight() {
  if (TFT_BL < 0) return;
  pinMode(TFT_BL, OUTPUT);
  for (int i = 0; i < 3; i++) {
    digitalWrite(TFT_BL, LOW);
    delay(150);
    digitalWrite(TFT_BL, HIGH);
    delay(150);
  }
  Serial.println("Backlight pin toggled 3 times, left HIGH.");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  printPinMap();
  toggleBacklight();
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
}

void loop() {
  for (const InitVariant &variant : VARIANTS) {
    Serial.printf("Running init variant: %s\n", variant.name);
    tft.initR(variant.tab);
    for (const ColorStep &step : COLORS) {
      Serial.printf("  %s fill %s\n", variant.name, step.name);
      tft.fillScreen(step.color);
      delay(COLOR_MS);
    }
    // Name the variant on screen, so the working one can be read off the display.
    tft.setCursor(4, 4);
    tft.setTextColor(ST77XX_BLACK);
    tft.print(variant.name);
    delay(1000);
  }
}
