/*
 * VitalFlow all-hardware test: ESP32-S3-WROOM-1 N16R8.
 * Tests every wired part at once. Standalone: no WiFi, no Firebase, no secrets.
 *
 * What it does
 *   TFT      shows a live status screen (if you can read it, the TFT works)
 *   Buttons  UP / DOWN / SELECT light up while held and count presses
 *   HX711    shows the raw reading (works without a load cell; the value
 *            is just noisy then). "OK" = the chip answers.
 *   MAX30102 checks the part ID (0x15), then shows live IR and RED values.
 *            Put a finger on the sensor: IR should jump well above the
 *            no-finger value.
 *   Amp      one short beep at boot, then a beep every time SELECT is pressed
 *
 * Upload: board "ESP32S3 Dev Module", PSRAM OPI, Flash 16 MB, USB CDC On Boot
 * Disabled, UART USB port (the one that shows as COM). Serial Monitor 115200.
 * Libraries: Adafruit ST7735 and ST7789, Adafruit GFX. Nothing else.
 *
 * Serial lines: "[ALL] LEVEL message", LEVEL = INFO, PASS, FAIL or WARN.
 */
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include "driver/i2s.h"

// ================= Pins (current repo map) =================
#define TFT_RST    5
#define TFT_DC     6
#define TFT_CS     10
#define TFT_MOSI   11
#define TFT_SCLK   12
#define I2C_SDA    38
#define I2C_SCL    39
#define HX711_DT   40
#define HX711_SCK  41
#define I2S_BCLK   20
#define I2S_LRC    21
#define I2S_DOUT   47
#define BTN_UP     4    // other side of each button to GND, INPUT_PULLUP
#define BTN_DOWN   42
#define BTN_SELECT 2

// ================= Settings =================
#define TFT_TAB        INITR_BLACKTAB  // if colours or edges look wrong try INITR_GREENTAB
#define TFT_ROT        3               // landscape 160x128
#define SAMPLE_RATE    16000
#define BEEP_HZ        1000
#define BEEP_MS        300
#define BEEP_LEVEL     6000            // 0..32767; raise for louder
#define MAX_ADDR       0x57
#define FINGER_IR_MIN  30000           // a guess: compare with and without a finger

#define GREY 0x7BEF

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

struct Btn {
  uint8_t pin;
  const char *name;
  bool down;
  uint32_t changedMs;
  uint16_t count;
};
Btn btn[3] = {{BTN_UP, "UP", false, 0, 0},
              {BTN_DOWN, "DOWN", false, 0, 0},
              {BTN_SELECT, "SELECT", false, 0, 0}};

long hxRaw = 0;
uint32_t hxReads = 0, hxLastReadMs = 0;
bool maxOk = false;
uint32_t maxIr = 0, maxRed = 0, maxSamples = 0, maxLastMs = 0;
uint16_t beepCount = 0;
bool ampOk = false;

// ---------------- HX711 (no library) ----------------
long hxReadRaw() {  // 24 data bits plus 1 pulse: channel A, gain 128
  long v = 0;
  noInterrupts();
  for (int i = 0; i < 24; i++) {
    digitalWrite(HX711_SCK, HIGH);
    delayMicroseconds(1);
    v = (v << 1) | digitalRead(HX711_DT);
    digitalWrite(HX711_SCK, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(HX711_SCK, HIGH);
  delayMicroseconds(1);
  digitalWrite(HX711_SCK, LOW);
  interrupts();
  if (v & 0x800000) v |= 0xFF000000;  // sign-extend 24 to 32 bits
  return v;
}

void hxPoll() {
  if (digitalRead(HX711_DT) == LOW) {  // LOW = a reading is ready
    hxRaw = hxReadRaw();
    hxReads++;
    hxLastReadMs = millis();
  }
}

bool hxAlive() { return hxReads > 0 && millis() - hxLastReadMs < 1000; }

// ---------------- MAX30102 (registers, no library) ----------------
bool maxWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MAX_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool maxRead(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(MAX_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MAX_ADDR, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool maxInit() {
  uint8_t id = 0;
  if (!maxRead(0xFF, &id, 1)) {
    Serial.println("[ALL] FAIL MAX30102 did not answer at 0x57");
    return false;
  }
  if (id != 0x15) {
    Serial.printf("[ALL] FAIL MAX30102 part ID 0x%02X, expected 0x15\n", id);
    return false;
  }
  maxWrite(0x09, 0x40);  // reset
  delay(100);
  maxWrite(0x08, 0x1F);  // FIFO: no averaging, rollover on, almost-full 15
  maxWrite(0x09, 0x03);  // SpO2 mode: red + IR
  maxWrite(0x0A, 0x27);  // ADC 4096 nA, 100 samples/s, 411 us pulses
  maxWrite(0x0C, 0x24);  // red LED about 7 mA
  maxWrite(0x0D, 0x24);  // IR LED about 7 mA
  maxWrite(0x04, 0);     // clear FIFO pointers
  maxWrite(0x05, 0);
  maxWrite(0x06, 0);
  Serial.println("[ALL] PASS MAX30102 part ID 0x15, sensor started");
  return true;
}

void maxPoll() {
  if (!maxOk) return;
  uint8_t wr, rd;
  if (!maxRead(0x04, &wr, 1) || !maxRead(0x06, &rd, 1)) {
    maxOk = false;  // dropped off the bus (loose wire?)
    Serial.println("[ALL] FAIL MAX30102 stopped answering");
    return;
  }
  int n = (wr - rd) & 0x1F;
  while (n-- > 0) {
    uint8_t b[6];
    if (!maxRead(0x07, b, 6)) break;
    maxRed = (((uint32_t)b[0] & 0x03) << 16) | ((uint32_t)b[1] << 8) | b[2];
    maxIr = (((uint32_t)b[3] & 0x03) << 16) | ((uint32_t)b[4] << 8) | b[5];
    maxSamples++;
    maxLastMs = millis();
  }
}

// ---------------- Amp (I2S, same setup as the main firmware) ----------------
bool ampInit() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };
  i2s_pin_config_t pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };
  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL) != ESP_OK) return false;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) return false;
  return true;
}

void playBeep() {
  if (!ampOk) return;
  const int total = (SAMPLE_RATE * BEEP_MS) / 1000;
  const int ramp = SAMPLE_RATE / 50;  // 20 ms fade in and out, avoids clicks
  int16_t buf[256 * 2];
  float phase = 0, inc = 2.0f * PI * BEEP_HZ / SAMPLE_RATE;
  int done = 0;
  size_t w;
  while (done < total) {
    int chunk = total - done;
    if (chunk > 256) chunk = 256;
    for (int i = 0; i < chunk; i++) {
      int pos = done + i, left = total - pos;
      int edge = pos < left ? pos : left;
      float env = edge >= ramp ? 1.0f : (float)edge / ramp;
      int16_t s = (int16_t)(sinf(phase) * BEEP_LEVEL * env);
      buf[2 * i] = s;
      buf[2 * i + 1] = s;
      phase += inc;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    done += chunk;
  }
  memset(buf, 0, sizeof(buf));
  i2s_write(I2S_NUM_0, buf, sizeof(buf), &w, portMAX_DELAY);
  beepCount++;
}

// ---------------- Buttons ----------------
void buttonsPoll() {
  for (int i = 0; i < 3; i++) {
    bool raw = digitalRead(btn[i].pin) == LOW;
    if (raw != btn[i].down && millis() - btn[i].changedMs > 25) {
      btn[i].down = raw;
      btn[i].changedMs = millis();
      if (raw) {
        btn[i].count++;
        Serial.printf("[ALL] INFO %s pressed (count %u)\n", btn[i].name, btn[i].count);
        if (i == 2) playBeep();  // SELECT = beep
      }
    }
  }
}

// ---------------- TFT ----------------
void putText(int x, int y, uint16_t fg, const char *s) {
  tft.setTextColor(fg, ST77XX_BLACK);
  tft.setCursor(x, y);
  tft.print(s);
}

void drawScreen() {
  char b[32];
  putText(0, 0, ST77XX_CYAN, "VitalFlow HW test");

  putText(0, 14, ST77XX_WHITE, "BTN");
  putText(30, 14, btn[0].down ? ST77XX_GREEN : GREY, "UP");
  putText(54, 14, btn[1].down ? ST77XX_GREEN : GREY, "DN");
  putText(78, 14, btn[2].down ? ST77XX_GREEN : GREY, "SEL");
  snprintf(b, sizeof b, "n %3u %3u %3u  ", btn[0].count, btn[1].count, btn[2].count);
  putText(30, 24, GREY, b);

  putText(0, 40, ST77XX_WHITE, "HX711");
  putText(48, 40, hxAlive() ? ST77XX_GREEN : ST77XX_RED, hxAlive() ? "OK     " : "NO DATA");
  snprintf(b, sizeof b, "raw %9ld    ", hxRaw);
  putText(0, 50, ST77XX_WHITE, b);

  putText(0, 66, ST77XX_WHITE, "MAX30102");
  putText(60, 66, maxOk ? ST77XX_GREEN : ST77XX_RED, maxOk ? "OK       " : "NO ANSWER");
  snprintf(b, sizeof b, "IR  %6lu       ", (unsigned long)maxIr);
  putText(0, 76, ST77XX_WHITE, b);
  snprintf(b, sizeof b, "RED %6lu       ", (unsigned long)maxRed);
  putText(0, 86, ST77XX_WHITE, b);
  bool finger = maxOk && maxIr > FINGER_IR_MIN;
  putText(96, 76, finger ? ST77XX_YELLOW : GREY, finger ? "FINGER" : "      ");

  putText(0, 102, ST77XX_WHITE, "AMP");
  putText(30, 102, ampOk ? ST77XX_GREEN : ST77XX_RED, ampOk ? "OK" : "FAIL");
  snprintf(b, sizeof b, "SEL=beep n %u   ", beepCount);
  putText(0, 112, GREY, b);
}

// ---------------- Setup and loop ----------------
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("\n[ALL] INFO VitalFlow all-hardware test, built %s %s\n", __DATE__, __TIME__);
  Serial.printf("[ALL] INFO TFT RST%d DC%d CS%d MOSI%d SCLK%d | I2C SDA%d SCL%d | HX711 DT%d SCK%d | I2S BCLK%d LRC%d DOUT%d | BTN %d %d %d\n",
                TFT_RST, TFT_DC, TFT_CS, TFT_MOSI, TFT_SCLK, I2C_SDA, I2C_SCL, HX711_DT, HX711_SCK,
                I2S_BCLK, I2S_LRC, I2S_DOUT, BTN_UP, BTN_DOWN, BTN_SELECT);

  for (int i = 0; i < 3; i++) {
    pinMode(btn[i].pin, INPUT_PULLUP);
  }
  delay(20);
  for (int i = 0; i < 3; i++) {
    if (digitalRead(btn[i].pin) == LOW) {
      Serial.printf("[ALL] WARN %s reads LOW at boot with no press: stuck or shorted?\n", btn[i].name);
    }
  }

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(TFT_TAB);
  tft.setRotation(TFT_ROT);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(1);
  Serial.println("[ALL] INFO TFT started: confirm the screen shows the status text");

  pinMode(HX711_SCK, OUTPUT);
  digitalWrite(HX711_SCK, LOW);
  pinMode(HX711_DT, INPUT_PULLUP);
  uint32_t t0 = millis();
  while (digitalRead(HX711_DT) == HIGH && millis() - t0 < 1000) delay(1);
  if (digitalRead(HX711_DT) == LOW) {
    Serial.println("[ALL] PASS HX711 answers (DT went LOW)");
  } else {
    Serial.println("[ALL] FAIL HX711 not ready: check power, GND, DT (GPIO40), SCK (GPIO41)");
  }

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  maxOk = maxInit();

  ampOk = ampInit();
  Serial.println(ampOk ? "[ALL] PASS amp I2S started, beep now" : "[ALL] FAIL amp I2S did not start");
  playBeep();

  Serial.println("[ALL] INFO running. Press buttons, press SELECT for a beep, put a finger on the MAX30102.");
}

void loop() {
  static uint32_t lastDraw = 0, lastSerial = 0, lastMax = 0;
  buttonsPoll();
  hxPoll();
  if (millis() - lastMax >= 40) {
    lastMax = millis();
    maxPoll();
  }
  if (millis() - lastDraw >= 200) {
    lastDraw = millis();
    drawScreen();
  }
  if (millis() - lastSerial >= 1000) {
    lastSerial = millis();
    Serial.printf("[ALL] INFO hx=%ld (reads %lu) max ir=%lu red=%lu (samples %lu) btn %u/%u/%u beeps %u\n",
                  hxRaw, (unsigned long)hxReads, (unsigned long)maxIr, (unsigned long)maxRed,
                  (unsigned long)maxSamples, btn[0].count, btn[1].count, btn[2].count, beepCount);
  }
}
