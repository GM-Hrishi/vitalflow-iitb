/*
 * VitalFlow button + display test: standalone, does not touch the main firmware.
 * Shows each button live on the TFT (landscape 160x128) and prints every change
 * to Serial at 115200.
 *
 * Flash over the board's COM (UART bridge) port with "USB CDC On Boot" = Disabled,
 * the same settings as the main firmware.
 * Libraries: Adafruit ST7735 and ST7789, Adafruit GFX (same as tft_bringup).
 *
 * Buttons: one leg to the GPIO, the diagonal leg to GND. INPUT_PULLUP, so
 * released = HIGH, pressed = LOW. No resistors.
 */
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// Same pins and init as vitalflow_v4.ino
#define TFT_RST  5
#define TFT_DC   6
#define TFT_CS   10
#define TFT_MOSI 11
#define TFT_SCLK 12

#define BTN_UP     4
#define BTN_DOWN   42
#define BTN_SELECT 2

const uint32_t DEBOUNCE_MS = 30;      // same as menu.h
const uint32_t LONG_PRESS_MS = 1500;  // same as menu.h: long OK = Back

// Colours from the VitalFlow TFT palette (RGB565)
const uint16_t C_BLACK = 0x0000, C_INK = 0xFFFF, C_MUTED = 0x9D95,
               C_TEAL = 0x5E57, C_AMBER = 0xF5EB, C_RED = 0xD123;

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

struct Button {
  const char *name;
  uint8_t pin;
  int16_t x;            // tile position on screen
  bool down;            // debounced state
  bool raw;             // last raw reading (true = pressed)
  uint32_t changedMs;   // when raw last changed
  uint32_t pressedMs;   // when the debounced press started
  uint16_t count;       // presses since boot
};

Button buttons[] = {
  {"UP", BTN_UP, 2, false, false, 0, 0, 0},
  {"DOWN", BTN_DOWN, 55, false, false, 0, 0, 0},
  {"OK", BTN_SELECT, 108, false, false, 0, 0, 0},
};
const uint8_t N = sizeof(buttons) / sizeof(buttons[0]);
const int16_t TILE_Y = 16, TILE_W = 50, TILE_H = 60;

bool longShown = false;  // long-press marker already drawn for this OK press
int16_t lastBarW = -1;

void centerText(const char *s, int16_t cx, int16_t y, uint8_t size, uint16_t fg, uint16_t bg) {
  int16_t w = strlen(s) * 6 * size - size;
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.setCursor(cx - w / 2, y);
  tft.print(s);
}

void drawTile(const Button &b) {
  uint16_t bg = b.down ? C_TEAL : C_BLACK;
  uint16_t fg = b.down ? C_BLACK : C_INK;
  int16_t cx = b.x + TILE_W / 2;
  tft.fillRect(b.x, TILE_Y, TILE_W, TILE_H, bg);
  tft.drawRect(b.x, TILE_Y, TILE_W, TILE_H, b.down ? C_TEAL : C_MUTED);
  centerText(b.name, cx, TILE_Y + 5, 1, fg, bg);
  char num[6];
  snprintf(num, sizeof(num), "%u", b.count);
  centerText(num, cx, TILE_Y + 20, 2, fg, bg);
  centerText(b.down ? "PRESSED" : "up", cx, TILE_Y + 40, 1, fg, bg);
  char gpio[8];
  snprintf(gpio, sizeof(gpio), "GPIO%u", b.pin);
  centerText(gpio, cx, TILE_Y + 50, 1, b.down ? C_BLACK : C_MUTED, bg);
}

void drawStatus(const char *msg, uint16_t color) {
  tft.fillRect(0, 106, 160, 10, C_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(color, C_BLACK);
  tft.setCursor(2, 107);
  tft.print(msg);
}

// OK hold bar: fills over 1.5 s, turns amber with "LONG = BACK" once reached.
void drawHoldBar(uint32_t heldMs) {
  int16_t w = heldMs >= LONG_PRESS_MS ? 156 : (int16_t)(156UL * heldMs / LONG_PRESS_MS);
  if (w == lastBarW) return;
  lastBarW = w;
  tft.fillRect(2, 92, 156, 8, C_BLACK);
  tft.drawRect(2, 92, 156, 8, C_MUTED);
  if (w > 0) tft.fillRect(2, 92, w, 8, heldMs >= LONG_PRESS_MS ? C_AMBER : C_TEAL);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== VitalFlow button + display test ===");

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3);  // landscape 160x128, same as the main firmware
  tft.fillScreen(C_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(C_INK, C_BLACK);
  tft.setCursor(2, 3);
  tft.print("BUTTON TEST");
  tft.setTextColor(C_MUTED, C_BLACK);
  tft.setCursor(98, 3);
  tft.print("hold OK");
  tft.drawFastHLine(0, 12, 160, C_MUTED);
  tft.setCursor(2, 82);
  tft.print("OK hold (1.5 s = Back)");
  drawHoldBar(0);
  tft.drawFastHLine(0, 117, 160, C_MUTED);
  tft.setCursor(2, 119);
  tft.print("Press each button once");

  uint32_t now = millis();
  bool stuck = false;
  for (uint8_t i = 0; i < N; i++) {
    Button &b = buttons[i];
    pinMode(b.pin, INPUT_PULLUP);
    delay(5);
    b.raw = digitalRead(b.pin) == LOW;
    b.down = b.raw;
    b.changedMs = now;
    b.pressedMs = now;
    Serial.printf("%-4s = GPIO%-2u  reads %s at boot\n", b.name, b.pin, b.raw ? "LOW (pressed?)" : "HIGH (ok)");
    if (b.raw) {
      stuck = true;
      char msg[27];
      snprintf(msg, sizeof(msg), "GPIO%u LOW at boot: short?", b.pin);
      drawStatus(msg, C_RED);
      Serial.printf("  WARNING: %s is LOW without a press. Check for a short to GND on the stripboard.\n", b.name);
    }
    drawTile(b);
  }
  if (!stuck) drawStatus("All buttons read HIGH: ok", C_TEAL);
}

void loop() {
  uint32_t now = millis();
  for (uint8_t i = 0; i < N; i++) {
    Button &b = buttons[i];
    bool raw = digitalRead(b.pin) == LOW;
    if (raw != b.raw) {
      b.raw = raw;
      b.changedMs = now;
    }
    if (b.raw != b.down && now - b.changedMs >= DEBOUNCE_MS) {
      b.down = b.raw;
      char msg[27];
      if (b.down) {
        b.count++;
        b.pressedMs = now;
        Serial.printf("%s pressed   (GPIO%u LOW)  count %u\n", b.name, b.pin, b.count);
        snprintf(msg, sizeof(msg), "%s pressed", b.name);
        drawStatus(msg, C_INK);
      } else {
        uint32_t held = now - b.pressedMs;
        bool isLong = b.pin == BTN_SELECT && held >= LONG_PRESS_MS;
        Serial.printf("%s released after %lu ms%s\n", b.name, (unsigned long)held, isLong ? "  (LONG = Back)" : "");
        snprintf(msg, sizeof(msg), "%s %s %lu ms", b.name, isLong ? "long" : "short", (unsigned long)held);
        drawStatus(msg, isLong ? C_AMBER : C_INK);
        if (b.pin == BTN_SELECT) {
          longShown = false;
          drawHoldBar(0);
        }
      }
      drawTile(b);
    }
  }

  // Live hold bar for OK, and one Serial line the moment it becomes a long press.
  Button &ok = buttons[2];
  if (ok.down) {
    uint32_t held = now - ok.pressedMs;
    drawHoldBar(held);
    if (held >= LONG_PRESS_MS && !longShown) {
      longShown = true;
      Serial.println("OK held 1.5 s: long press (Back) reached");
      drawStatus("OK long press = BACK", C_AMBER);
    }
  }
  delay(5);
}
