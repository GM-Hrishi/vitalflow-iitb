/*
 * VitalFlow hardware MENU test: ESP32-S3-WROOM-1 N16R8.
 * Standalone: no Firebase, no secrets, nothing is stored (the FFat check writes
 * and deletes one tiny file, and never formats). Pick a test on the TFT with the
 * three buttons, run it, hold OK to come back to the menu.
 *
 * Buttons (wired UP GPIO4, DOWN GPIO42, OK GPIO2, other side to GND)
 *   Menu:        UP / DOWN move, short OK opens the test
 *   Inside test: hold OK for 1 s = back to the menu (a short OK does the test's action)
 *   Serial 115200: type 1..9 to jump to a test, m for the menu
 *
 * Tests
 *   1 Auto check      runs every check that needs no hands and shows PASS / FAIL / WARN
 *   2 Buttons         live state, press counts, raw edges (many more raw edges than
 *                     presses = contact bounce), hold timer
 *   3 Display         10 patterns: colour bars, corner markers, text sizes, solid
 *                     colours, checkerboard, moving bar. UP / DOWN change pattern
 *   4 HX711           raw reading, tare (OK), delta, noise, reads per second
 *   5 MAX30102        IR / RED, finger detect, pulse waveform, rough BPM.
 *                     UP / DOWN change LED current
 *   6 Amp             tone: UP = frequency, DOWN = level, OK = play
 *   7 I2C scan        lists every address on SDA 38 / SCL 39 (expect 0x57)
 *   8 Wi-Fi scan      nearby 2.4 GHz networks and signal (tests the radio)
 *   9 System info     chip, flash, PSRAM, heap, uptime, reset reason, MAC
 *
 * Upload: board "ESP32S3 Dev Module", PSRAM OPI, Flash 16 MB, partition scheme
 * 16M Flash (3MB APP / 9.9MB FATFS), USB CDC On Boot Disabled, UART USB port.
 * Libraries: Adafruit ST7735 and ST7789, Adafruit GFX. Nothing else.
 * Serial lines: "[HW] LEVEL message", LEVEL = INFO, PASS, FAIL or WARN.
 */
#include <SPI.h>
#include <Wire.h>
#include <WiFi.h>
#include <FFat.h>
#include <stdarg.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include "driver/i2s.h"
#include "esp_system.h"

// ================= Pins (as wired on the stripboard) =================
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
#define BTN_UP     4
#define BTN_DOWN   42
#define BTN_SELECT 2

// ================= Settings =================
#define TFT_TAB        INITR_BLACKTAB  // if colours or edges look wrong try INITR_GREENTAB
#define TFT_ROT        3               // landscape 160x128
#define LONG_MS        1000            // hold OK this long = back to the menu
#define SAMPLE_RATE    16000
#define MAX_ADDR       0x57
#define FINGER_IR_MIN  30000           // a guess: compare with and without a finger
#define GREY           0x7BEF
#define COLS           26              // characters per line at text size 1
#define ROWS           13              // text rows at 10 px

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

enum Page { P_MENU = 0, P_AUTO, P_BTN, P_TFT, P_HX, P_MAX, P_AMP, P_I2C, P_WIFI, P_SYS };
const char *ITEM[9] = {"Auto check", "Buttons", "Display patterns", "HX711 load cell", "MAX30102 pulse",
                       "Amp and speaker", "I2C scan", "Wi-Fi scan", "System info"};
Page page = P_MENU;
int menuSel = 0;

// ================= Text helper: one padded line, row 0..12 =================
void line(int row, uint16_t fg, const char *fmt, ...) {
  char b[64];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  size_t n = strlen(b);
  if (n > COLS) n = COLS;
  while (n < COLS) b[n++] = ' ';
  b[COLS] = 0;
  tft.setTextSize(1);
  tft.setTextColor(fg, ST77XX_BLACK);
  tft.setCursor(0, row * 10);
  tft.print(b);
}

// ================= Buttons =================
struct Button {
  uint8_t pin;
  const char *name;
  bool down, lastRaw;
  uint32_t changedMs, pressedMs, repeatMs;
  uint16_t presses, rawEdges;
};
Button B[3] = {{BTN_UP, "UP", false, false, 0, 0, 0, 0, 0},
               {BTN_DOWN, "DOWN", false, false, 0, 0, 0, 0, 0},
               {BTN_SELECT, "OK", false, false, 0, 0, 0, 0, 0}};
bool evUp, evDown, evOkShort, evOkLong, okLongUsed = false;
uint32_t okHeldMs = 0;
const char *lastBtnEvent = "none";

void buttonsUpdate() {
  evUp = evDown = evOkShort = evOkLong = false;
  uint32_t now = millis();
  for (int i = 0; i < 3; i++) {
    bool raw = digitalRead(B[i].pin) == LOW;
    if (raw && !B[i].lastRaw) B[i].rawEdges++;
    B[i].lastRaw = raw;
    if (raw != B[i].down && now - B[i].changedMs > 25) {  // 25 ms debounce
      B[i].down = raw;
      B[i].changedMs = now;
      if (raw) {
        B[i].presses++;
        B[i].pressedMs = now;
        B[i].repeatMs = now;
        lastBtnEvent = B[i].name;
        Serial.printf("[HW] INFO %s pressed (n %u, raw edges %u)\n", B[i].name, B[i].presses, B[i].rawEdges);
        if (i == 0) evUp = true;
        if (i == 1) evDown = true;
        if (i == 2) okLongUsed = false;
      } else if (i == 2 && !okLongUsed) {
        evOkShort = true;  // short OK fires on release
      }
    }
  }
  for (int i = 0; i < 2; i++) {  // auto-repeat for UP / DOWN
    if (B[i].down && now - B[i].pressedMs > 450 && now - B[i].repeatMs > 130) {
      B[i].repeatMs = now;
      if (i == 0) evUp = true;
      else evDown = true;
    }
  }
  if (B[2].down && !okLongUsed && now - B[2].pressedMs >= LONG_MS) {
    evOkLong = true;
    okLongUsed = true;
  }
  okHeldMs = B[2].down ? now - B[2].pressedMs : 0;
}

// ================= HX711 (bit-banged, no library) =================
long hxRaw = 0;
uint32_t hxReads = 0, hxLastReadMs = 0;
long hxRing[20];
int hxN = 0, hxIdx = 0;
long hxTare = 0;
bool hxTared = false;
uint32_t hxCountWin = 0, hxWinStart = 0, hxRate = 0;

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
    hxRing[hxIdx] = hxRaw;
    hxIdx = (hxIdx + 1) % 20;
    if (hxN < 20) hxN++;
    hxCountWin++;
  }
}

// ================= MAX30102 (registers, no library) =================
bool maxOk = false;
uint32_t maxIr = 0, maxRed = 0, maxSamples = 0;
uint8_t maxLed = 0x24;  // about 0.2 mA per step
float maxDc = 0, maxSm = 0, maxHi = 0, maxLo = 0;
bool maxHaveDc = false;
uint32_t maxLastBeatMs = 0;
float bpmRing[4] = {0, 0, 0, 0};
int bpmN = 0, bpmIdx = 0;
uint32_t bpmLastMs = 0;
int16_t wave[100];
uint8_t waveHead = 0;
bool waveFull = false;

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
    Serial.println("[HW] FAIL MAX30102 did not answer at 0x57");
    return false;
  }
  if (id != 0x15) {
    Serial.printf("[HW] FAIL MAX30102 part ID 0x%02X, expected 0x15\n", id);
    return false;
  }
  maxWrite(0x09, 0x40);  // reset
  delay(100);
  maxWrite(0x08, 0x1F);  // FIFO: no averaging, rollover on, almost-full 15
  maxWrite(0x09, 0x03);  // SpO2 mode: red + IR
  maxWrite(0x0A, 0x27);  // ADC 4096 nA, 100 samples/s, 411 us pulses
  maxWrite(0x0C, maxLed);
  maxWrite(0x0D, maxLed);
  maxWrite(0x04, 0);     // clear FIFO pointers
  maxWrite(0x05, 0);
  maxWrite(0x06, 0);
  Serial.println("[HW] PASS MAX30102 part ID 0x15, sensor started");
  return true;
}

void maxResetPulse() {
  maxHaveDc = false;
  maxSm = maxHi = maxLo = 0;
  maxLastBeatMs = 0;
  bpmN = 0;
  bpmIdx = 0;
  bpmLastMs = 0;
  waveHead = 0;
  waveFull = false;
  for (int i = 0; i < 100; i++) wave[i] = 0;
}

void onMaxSample(uint32_t ir, uint32_t now) {  // rough pulse finder, only to prove the sensor sees a pulse
  if (!maxHaveDc) {
    maxDc = (float)ir;
    maxHaveDc = true;
  }
  maxDc += ((float)ir - maxDc) * 0.005f;  // about 2 s time constant at 100 samples/s
  float ac = (float)ir - maxDc;
  float prevSm = maxSm;
  maxSm = maxSm * 0.8f + ac * 0.2f;
  maxHi = maxSm > maxHi ? maxSm : maxHi * 0.995f;
  maxLo = maxSm < maxLo ? maxSm : maxLo * 0.995f;
  if (maxSamples % 3 == 0) {  // keep every 3rd sample: the strip shows about 3 s
    float v = maxSm;
    if (v > 30000) v = 30000;
    if (v < -30000) v = -30000;
    wave[waveHead] = (int16_t)v;
    waveHead = (waveHead + 1) % 100;
    if (waveHead == 0) waveFull = true;
  }
  bool finger = ir > FINGER_IR_MIN;
  if (!finger) {
    maxLastBeatMs = 0;
    return;
  }
  if (prevSm < 0 && maxSm >= 0 && (maxHi - maxLo) > 60.0f) {  // upward zero crossing with some amplitude
    if (maxLastBeatMs != 0) {
      uint32_t iv = now - maxLastBeatMs;
      if (iv >= 333 && iv <= 1500) {
        bpmRing[bpmIdx] = 60000.0f / (float)iv;
        bpmIdx = (bpmIdx + 1) % 4;
        if (bpmN < 4) bpmN++;
        bpmLastMs = now;
      }
    }
    maxLastBeatMs = now;
  }
}

void maxPoll() {
  if (!maxOk) return;
  uint8_t wr, rd;
  if (!maxRead(0x04, &wr, 1) || !maxRead(0x06, &rd, 1)) {
    maxOk = false;  // dropped off the bus (loose wire?)
    Serial.println("[HW] FAIL MAX30102 stopped answering");
    return;
  }
  int n = (wr - rd) & 0x1F;
  while (n-- > 0) {
    uint8_t b[6];
    if (!maxRead(0x07, b, 6)) break;
    maxRed = (((uint32_t)b[0] & 0x03) << 16) | ((uint32_t)b[1] << 8) | b[2];
    maxIr = (((uint32_t)b[3] & 0x03) << 16) | ((uint32_t)b[4] << 8) | b[5];
    maxSamples++;
    onMaxSample(maxIr, millis());
  }
}

// ================= Amp (I2S, same setup as the main firmware) =================
bool ampOk = false;
const int AMP_LEVELS[4] = {2000, 6000, 12000, 20000};
int ampHz = 1000, ampLv = 1;
uint16_t ampBeeps = 0;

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

void playTone(int hz, int ms, int level) {
  if (!ampOk) return;
  const int total = (SAMPLE_RATE * ms) / 1000;
  const int ramp = SAMPLE_RATE / 50;  // 20 ms fade in and out, avoids clicks
  int16_t buf[256 * 2];
  float phase = 0, inc = 2.0f * PI * hz / SAMPLE_RATE;
  int done = 0;
  size_t w;
  while (done < total) {
    int chunk = total - done;
    if (chunk > 256) chunk = 256;
    for (int i = 0; i < chunk; i++) {
      int pos = done + i, left = total - pos;
      int edge = pos < left ? pos : left;
      float env = edge >= ramp ? 1.0f : (float)edge / ramp;
      int16_t s = (int16_t)(sinf(phase) * level * env);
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
  ampBeeps++;
}

// ================= Menu =================
void drawMenu() {
  line(0, ST77XX_CYAN, "VitalFlow HW test");
  for (int i = 0; i < 9; i++) {
    bool s = (i == menuSel);
    line(i + 1, s ? ST77XX_YELLOW : ST77XX_WHITE, "%c %d %s", s ? '>' : ' ', i + 1, ITEM[i]);
  }
  line(11, GREY, "serial: 1-9 jump, m menu");
  line(12, GREY, "UP/DN move   OK enter");
}

// ================= 1 Auto check =================
enum { ST_PEND, ST_PASS, ST_FAIL, ST_WARN };
int autoPass, autoFail, autoWarn;

void autoRow(int idx, const char *name, int st, const char *note) {
  const char *s = st == ST_PASS ? "PASS" : st == ST_FAIL ? "FAIL" : st == ST_WARN ? "WARN" : "....";
  uint16_t c = st == ST_PASS ? ST77XX_GREEN : st == ST_FAIL ? ST77XX_RED : st == ST_WARN ? ST77XX_YELLOW : GREY;
  line(idx + 1, c, "%-9s %s %s", name, s, note);
  if (st == ST_PEND) return;
  Serial.printf("[HW] %s %s: %s\n", s, name, note);
  if (st == ST_PASS) autoPass++;
  else if (st == ST_FAIL) autoFail++;
  else autoWarn++;
}

void runAuto() {
  tft.fillScreen(ST77XX_BLACK);
  line(0, ST77XX_CYAN, "Auto check");
  autoPass = autoFail = autoWarn = 0;
  char n[24];

  // 0 Buttons idle
  {
    bool stuck = false;
    for (int i = 0; i < 3; i++)
      if (digitalRead(B[i].pin) == LOW) stuck = true;
    if (stuck) autoRow(0, "Buttons", ST_FAIL, "one is LOW");
    else autoRow(0, "Buttons", ST_PASS, "idle high");
  }
  // 1 I2C 0x57
  Wire.beginTransmission(MAX_ADDR);
  if (Wire.endTransmission() == 0) autoRow(1, "I2C", ST_PASS, "0x57 seen");
  else autoRow(1, "I2C", ST_FAIL, "no 0x57");
  // 2 MAX30102 part ID
  if (maxInit()) {
    maxOk = true;
    autoRow(2, "MAX30102", ST_PASS, "ID 0x15");
  } else {
    maxOk = false;
    autoRow(2, "MAX30102", ST_FAIL, "no/bad ID");
  }
  // 3 HX711 answers
  {
    pinMode(HX711_SCK, OUTPUT);
    digitalWrite(HX711_SCK, LOW);
    uint32_t t0 = millis();
    while (digitalRead(HX711_DT) == HIGH && millis() - t0 < 1000) delay(1);
    if (digitalRead(HX711_DT) == LOW) autoRow(3, "HX711", ST_PASS, "answers");
    else autoRow(3, "HX711", ST_FAIL, "DT stuck hi");
  }
  // 4 Amp driver
  if (ampOk) autoRow(4, "Amp I2S", ST_PASS, "driver ok");
  else autoRow(4, "Amp I2S", ST_FAIL, "no driver");
  // 5 PSRAM
  {
    uint32_t ps = ESP.getPsramSize();
    if (ps >= 7u * 1024u * 1024u) {
      snprintf(n, sizeof n, "%u MB", (unsigned)(ps / (1024u * 1024u)));
      autoRow(5, "PSRAM", ST_PASS, n);
    } else {
      autoRow(5, "PSRAM", ST_FAIL, "PSRAM=OPI?");
    }
  }
  // 6 Flash
  {
    uint32_t fl = ESP.getFlashChipSize();
    snprintf(n, sizeof n, "%u MB", (unsigned)(fl / (1024u * 1024u)));
    autoRow(6, "Flash", fl >= 15u * 1024u * 1024u ? ST_PASS : ST_WARN, n);
  }
  // 7 FFat (never formats)
  if (FFat.begin(false)) {
    bool ok = false;
    File f = FFat.open("/hwtest.tmp", FILE_WRITE);
    if (f) {
      f.print("ok");
      f.close();
      File r = FFat.open("/hwtest.tmp", FILE_READ);
      if (r) {
        ok = r.available() == 2;
        r.close();
      }
      FFat.remove("/hwtest.tmp");
    }
    snprintf(n, sizeof n, "%u KB", (unsigned)(FFat.totalBytes() / 1024u));
    autoRow(7, "FFat", ok ? ST_PASS : ST_FAIL, ok ? n : "write fail");
    FFat.end();
  } else {
    autoRow(7, "FFat", ST_WARN, "no format");
  }
  // 8 Wi-Fi scan
  autoRow(8, "Wi-Fi", ST_PEND, "scanning");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(50);
  int nw = WiFi.scanNetworks();
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  if (nw > 0) {
    snprintf(n, sizeof n, "%d nets", nw);
    autoRow(8, "Wi-Fi", ST_PASS, n);
  } else {
    autoRow(8, "Wi-Fi", ST_WARN, "none found");
  }
  line(10, autoFail ? ST77XX_RED : ST77XX_GREEN, "%d PASS  %d FAIL  %d WARN", autoPass, autoFail, autoWarn);
  line(11, GREY, "FFat WARN is normal on a");
  line(12, GREY, "new board. OK=rerun");
  Serial.printf("[HW] INFO auto check done: %d pass, %d fail, %d warn\n", autoPass, autoFail, autoWarn);
}

// ================= 2 Buttons =================
void drawButtons() {
  static const int X[3] = {4, 58, 112};
  for (int i = 0; i < 3; i++) {
    bool d = B[i].down;
    tft.fillRect(X[i], 14, 44, 28, d ? ST77XX_GREEN : ST77XX_BLACK);
    tft.drawRect(X[i], 14, 44, 28, d ? ST77XX_GREEN : GREY);
    tft.setTextSize(1);
    tft.setTextColor(d ? ST77XX_BLACK : GREY, d ? ST77XX_GREEN : ST77XX_BLACK);
    tft.setCursor(X[i] + 22 - (int)strlen(B[i].name) * 3, 24);
    tft.print(B[i].name);
    char b[16];
    snprintf(b, sizeof b, "n%-3u r%-3u", B[i].presses, B[i].rawEdges);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(X[i] - 2, 46);
    tft.print(b);
  }
  line(7, ST77XX_WHITE, "last: %s", lastBtnEvent);
  line(8, ST77XX_WHITE, "OK held %.1f s", okHeldMs / 1000.0f);
  int w = (int)(156.0f * (okHeldMs > LONG_MS ? LONG_MS : okHeldMs) / LONG_MS);
  tft.fillRect(0, 92, 156, 6, ST77XX_BLACK);
  if (w > 0) tft.fillRect(0, 92, w, 6, ST77XX_YELLOW);
  line(10, GREY, "n=presses r=raw edges");
  line(11, GREY, "r >> n = contact bounce");
  line(12, GREY, "hold OK 1 s = menu");
}

void enterButtons() {
  line(0, ST77XX_CYAN, "Buttons");
  for (int i = 0; i < 3; i++) {
    B[i].presses = 0;
    B[i].rawEdges = 0;
  }
  lastBtnEvent = "none";
  drawButtons();
}

void tickButtons() {
  static uint32_t last = 0;
  if (millis() - last >= 60) {
    last = millis();
    drawButtons();
  }
}

// ================= 3 Display patterns =================
const int PAT_N = 10;
int patIdx = 0;

void patLabel() {
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(130, 120);
  tft.printf("%d/%d", patIdx + 1, PAT_N);
}

void drawPattern(int p) {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(1);
  switch (p) {
    case 0: {  // colour bars on top, grey ramp below
      const uint16_t bars[8] = {ST77XX_WHITE, ST77XX_YELLOW, ST77XX_CYAN, ST77XX_GREEN,
                                ST77XX_MAGENTA, ST77XX_RED, ST77XX_BLUE, ST77XX_BLACK};
      for (int i = 0; i < 8; i++) tft.fillRect(i * 20, 0, 20, 64, bars[i]);
      for (int i = 0; i < 16; i++) {
        uint8_t v = i * 17;
        tft.fillRect(i * 10, 64, 10, 56, tft.color565(v, v, v));
      }
      patLabel();
      break;
    }
    case 1: {  // edges and orientation
      tft.drawRect(0, 0, 160, 128, ST77XX_WHITE);
      tft.fillRect(0, 0, 8, 8, ST77XX_RED);
      tft.fillRect(152, 0, 8, 8, ST77XX_GREEN);
      tft.fillRect(0, 120, 8, 8, ST77XX_BLUE);
      tft.fillRect(152, 120, 8, 8, ST77XX_YELLOW);
      tft.drawFastHLine(0, 64, 160, GREY);
      tft.drawFastVLine(80, 0, 128, GREY);
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.setCursor(53, 40);
      tft.print("160 x 128");
      tft.setCursor(14, 80);
      tft.print("R TL, G TR, B BL, Y BR");
      patLabel();
      break;
    }
    case 2: {  // text sizes
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.setCursor(0, 4);
      tft.print("Size 1  ABCabc 0123 !?%");
      tft.setTextSize(2);
      tft.setCursor(0, 24);
      tft.print("Size 2 ABC");
      tft.setTextSize(3);
      tft.setCursor(0, 52);
      tft.print("Size 3");
      tft.setTextSize(1);
      patLabel();
      break;
    }
    case 3: tft.fillScreen(ST77XX_RED); break;
    case 4: tft.fillScreen(ST77XX_GREEN); break;
    case 5: tft.fillScreen(ST77XX_BLUE); break;
    case 6: tft.fillScreen(ST77XX_WHITE); break;
    case 7: tft.fillScreen(ST77XX_BLACK); break;
    case 8: {  // checkerboard 8 px
      for (int y = 0; y < 16; y++)
        for (int x = 0; x < 20; x++)
          if ((x + y) & 1) tft.fillRect(x * 8, y * 8, 8, 8, ST77XX_WHITE);
      patLabel();
      break;
    }
    case 9: patLabel(); break;  // moving bar: see tickPattern()
  }
  Serial.printf("[HW] INFO display pattern %d/%d\n", p + 1, PAT_N);
}

void tickPattern() {
  if (evUp) {
    patIdx = (patIdx + 1) % PAT_N;
    drawPattern(patIdx);
  }
  if (evDown) {
    patIdx = (patIdx + PAT_N - 1) % PAT_N;
    drawPattern(patIdx);
  }
  if (patIdx == 9) {  // moving bar: smooth motion, no flicker or tearing means the bus is healthy
    static uint32_t last = 0;
    static int bx = 0;
    if (millis() - last >= 20) {
      last = millis();
      tft.fillRect(bx, 0, 8, 118, ST77XX_BLACK);
      bx = (bx + 4) % 152;
      tft.fillRect(bx, 0, 8, 118, ST77XX_WHITE);
    }
  }
}

// ================= 4 HX711 =================
void drawHx() {
  uint32_t now = millis();
  bool alive = hxReads > 0 && now - hxLastReadMs < 1000;
  bool sat = alive && (hxRaw >= 8388600L || hxRaw <= -8388600L);
  if (!alive) line(1, ST77XX_RED, "NO DATA: check DT/SCK/VCC");
  else if (sat) line(1, ST77XX_RED, "SATURATED: check wiring");
  else line(1, ST77XX_GREEN, "OK: chip answers");
  line(2, ST77XX_WHITE, "raw   %9ld", hxRaw);
  if (hxTared) {
    line(3, ST77XX_WHITE, "tare  %9ld", hxTare);
    line(4, ST77XX_YELLOW, "delta %9ld", hxRaw - hxTare);
  } else {
    line(3, GREY, "tare  not set (OK)");
    line(4, GREY, "delta -");
  }
  long mn = hxRaw, mx = hxRaw;
  for (int i = 0; i < hxN; i++) {
    if (hxRing[i] < mn) mn = hxRing[i];
    if (hxRing[i] > mx) mx = hxRing[i];
  }
  line(5, ST77XX_WHITE, "rate %2u/s  p-p %7ld", (unsigned)hxRate, mx - mn);
}

void enterHx() {
  hxN = 0;
  hxIdx = 0;
  hxReads = 0;
  hxTared = false;
  hxCountWin = 0;
  hxWinStart = millis();
  hxRate = 0;
  pinMode(HX711_SCK, OUTPUT);
  digitalWrite(HX711_SCK, LOW);
  pinMode(HX711_DT, INPUT_PULLUP);
  line(0, ST77XX_CYAN, "HX711 load cell");
  line(7, GREY, "Press the load cell: delta");
  line(8, GREY, "should move clearly.");
  line(9, GREY, "Goes the wrong way? swap");
  line(10, GREY, "A+ and A-. No cell = noise");
  line(12, GREY, "OK=tare  hold OK=menu");
  drawHx();
}

void tickHx() {
  hxPoll();
  uint32_t now = millis();
  if (evOkShort) {
    if (hxN >= 5) {
      int k = hxN < 10 ? hxN : 10;
      double s = 0;
      for (int i = 1; i <= k; i++) s += hxRing[(hxIdx - i + 20) % 20];
      hxTare = (long)(s / k);
      hxTared = true;
      Serial.printf("[HW] INFO HX711 tare set to %ld\n", hxTare);
    } else {
      Serial.println("[HW] WARN HX711 tare needs a few readings first");
    }
  }
  if (now - hxWinStart >= 1000) {
    hxRate = hxCountWin;
    hxCountWin = 0;
    hxWinStart = now;
    Serial.printf("[HW] INFO HX711 raw=%ld rate=%u/s tared=%d delta=%ld\n", hxRaw, (unsigned)hxRate, hxTared,
                  hxTared ? hxRaw - hxTare : 0L);
  }
  static uint32_t lastDraw = 0;
  if (now - lastDraw >= 150) {
    lastDraw = now;
    drawHx();
  }
}

// ================= 5 MAX30102 =================
int16_t prevY[100];
bool prevValid = false;

void drawMax() {
  bool finger = maxOk && maxIr > FINGER_IR_MIN;
  if (!maxOk) line(1, ST77XX_RED, "NO ANSWER at 0x57");
  else line(1, ST77XX_GREEN, "OK: ID 0x15, running");
  line(2, ST77XX_WHITE, "IR %6lu  RED %6lu", (unsigned long)maxIr, (unsigned long)maxRed);
  line(3, finger ? ST77XX_YELLOW : GREY, "LED %2d mA  %s", (int)(maxLed * 0.2f + 0.5f),
       finger ? "FINGER" : "no finger");
  bool bpmFresh = finger && bpmN >= 2 && millis() - bpmLastMs < 3000;
  if (bpmFresh) {
    float s = 0;
    for (int i = 0; i < bpmN; i++) s += bpmRing[i];
    line(4, ST77XX_GREEN, "BPM ~%3d (rough)", (int)(s / bpmN + 0.5f));
  } else {
    line(4, GREY, "BPM -- (needs finger)");
  }
  // waveform strip, y 50..108, chronological order, erase old line then draw new
  int cnt = waveFull ? 100 : waveHead;
  if (cnt < 2) return;
  int start = waveFull ? waveHead : 0;
  int16_t mn = 32767, mx = -32768;
  for (int k = 0; k < cnt; k++) {
    int16_t v = wave[(start + k) % 100];
    if (v < mn) mn = v;
    if (v > mx) mx = v;
  }
  int range = mx - mn;
  if (range < 40) range = 40;
  int16_t ny[100];
  for (int k = 0; k < cnt; k++) {
    int16_t v = wave[(start + k) % 100];
    ny[k] = 108 - (int)((long)(v - mn) * 56 / range);
  }
  if (prevValid) {
    for (int k = 0; k < 99; k++) tft.drawLine(k * 159 / 99, prevY[k], (k + 1) * 159 / 99, prevY[k + 1], ST77XX_BLACK);
  }
  for (int k = cnt; k < 100; k++) ny[k] = 108;
  for (int k = 0; k < 99; k++) tft.drawLine(k * 159 / 99, ny[k], (k + 1) * 159 / 99, ny[k + 1], ST77XX_GREEN);
  for (int k = 0; k < 100; k++) prevY[k] = ny[k];
  prevValid = true;
}

void enterMax() {
  maxResetPulse();
  prevValid = false;
  maxOk = maxInit();
  line(0, ST77XX_CYAN, "MAX30102 pulse sensor");
  line(11, GREY, "UP/DN LED current");
  line(12, GREY, "put finger on; hold OK=menu");
  drawMax();
}

void tickMax() {
  static uint32_t lastPoll = 0, lastDraw = 0, lastLog = 0;
  uint32_t now = millis();
  if (!maxOk && now - lastPoll >= 1000) {  // retry if it was missing
    lastPoll = now;
    maxOk = maxInit();
  }
  if (evUp || evDown) {
    int v = maxLed + (evUp ? 8 : -8);
    if (v < 8) v = 8;
    if (v > 120) v = 120;
    maxLed = (uint8_t)v;
    maxWrite(0x0C, maxLed);
    maxWrite(0x0D, maxLed);
    Serial.printf("[HW] INFO MAX30102 LED step %u (about %d mA)\n", maxLed, (int)(maxLed * 0.2f + 0.5f));
  }
  if (now - lastPoll >= 25) {
    lastPoll = now;
    maxPoll();
  }
  if (now - lastDraw >= 120) {
    lastDraw = now;
    drawMax();
  }
  if (now - lastLog >= 1000) {
    lastLog = now;
    Serial.printf("[HW] INFO MAX30102 ir=%lu red=%lu samples=%lu led=%u finger=%d\n", (unsigned long)maxIr,
                  (unsigned long)maxRed, (unsigned long)maxSamples, maxLed, (int)(maxIr > FINGER_IR_MIN));
  }
}

// ================= 6 Amp =================
void drawAmp() {
  line(1, ampOk ? ST77XX_GREEN : ST77XX_RED, ampOk ? "I2S driver OK" : "I2S driver FAILED");
  line(3, ST77XX_WHITE, "Freq  %4d Hz", ampHz);
  line(4, ST77XX_WHITE, "Level %5d  (%d of 4)", AMP_LEVELS[ampLv], ampLv + 1);
  line(5, ST77XX_WHITE, "Beeps played %u", ampBeeps);
  line(7, GREY, "UP   frequency +100 Hz");
  line(8, GREY, "DOWN next level");
  line(9, GREY, "OK   play 300 ms tone");
  line(10, GREY, "Silent? check VIN 5V, SD,");
  line(11, GREY, "GAIN, speaker wires");
  line(12, GREY, "hold OK 1 s = menu");
}

void enterAmp() {
  line(0, ST77XX_CYAN, "Amp and speaker");
  drawAmp();
}

void tickAmp() {
  bool changed = false;
  if (evUp) {
    ampHz += 100;
    if (ampHz > 3000) ampHz = 400;
    changed = true;
  }
  if (evDown) {
    ampLv = (ampLv + 1) % 4;
    changed = true;
  }
  if (evOkShort) {
    Serial.printf("[HW] INFO amp tone %d Hz level %d\n", ampHz, AMP_LEVELS[ampLv]);
    playTone(ampHz, 300, AMP_LEVELS[ampLv]);
    changed = true;
  }
  if (changed) drawAmp();
}

// ================= 7 I2C scan =================
void scanI2c() {
  tft.fillScreen(ST77XX_BLACK);
  line(0, ST77XX_CYAN, "I2C scan SDA%d SCL%d", I2C_SDA, I2C_SCL);
  int found = 0, row = 1;
  bool have57 = false;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      found++;
      if (a == MAX_ADDR) have57 = true;
      if (row <= 9) line(row++, ST77XX_GREEN, "0x%02X%s", a, a == MAX_ADDR ? "  MAX30102" : "");
      Serial.printf("[HW] INFO I2C device at 0x%02X\n", a);
    }
  }
  if (!found) line(1, ST77XX_RED, "no devices found");
  line(10, have57 ? ST77XX_GREEN : ST77XX_RED, have57 ? "0x57 present" : "0x57 MISSING");
  line(12, GREY, "OK=rescan  hold OK=menu");
  Serial.printf("[HW] %s I2C scan: %d device(s), 0x57 %s\n", have57 ? "PASS" : "FAIL", found,
                have57 ? "present" : "missing");
}

// ================= 8 Wi-Fi scan =================
void scanWifi() {
  tft.fillScreen(ST77XX_BLACK);
  line(0, ST77XX_CYAN, "Wi-Fi scan");
  line(2, ST77XX_YELLOW, "scanning 2.4 GHz ...");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(50);
  int n = WiFi.scanNetworks();
  tft.fillScreen(ST77XX_BLACK);
  line(0, ST77XX_CYAN, "Wi-Fi: %d networks", n < 0 ? 0 : n);
  if (n <= 0) {
    line(2, ST77XX_RED, "none found / scan failed");
    Serial.println("[HW] FAIL Wi-Fi scan found nothing");
  } else {
    int idx[40];
    int m = n < 40 ? n : 40;
    for (int i = 0; i < m; i++) idx[i] = i;
    for (int i = 1; i < m; i++) {  // insertion sort, strongest first
      int k = idx[i], j = i - 1;
      while (j >= 0 && WiFi.RSSI(idx[j]) < WiFi.RSSI(k)) {
        idx[j + 1] = idx[j];
        j--;
      }
      idx[j + 1] = k;
    }
    for (int r = 0; r < 9 && r < m; r++) {
      int k = idx[r];
      String s = WiFi.SSID(k);
      if (s.length() == 0) s = "(hidden)";
      line(r + 1, ST77XX_WHITE, "%-14.14s %4d c%d", s.c_str(), (int)WiFi.RSSI(k), (int)WiFi.channel(k));
      Serial.printf("[HW] INFO Wi-Fi %s %d dBm ch %d\n", s.c_str(), (int)WiFi.RSSI(k), (int)WiFi.channel(k));
    }
    int best = WiFi.RSSI(idx[0]);
    line(10, best > -75 ? ST77XX_GREEN : ST77XX_YELLOW, "best %d dBm (> -75 good)", best);
    Serial.printf("[HW] PASS Wi-Fi scan: %d networks, best %d dBm\n", n, best);
  }
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  line(12, GREY, "OK=rescan  hold OK=menu");
}

// ================= 9 System info =================
const char *resetName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "PANIC (crash)";
    case ESP_RST_INT_WDT: return "int watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default: return "other";
  }
}

void drawSys() {
  uint64_t m = ESP.getEfuseMac();
  line(1, ST77XX_WHITE, "%s rev %d  %d cores", ESP.getChipModel(), (int)ESP.getChipRevision(), (int)ESP.getChipCores());
  line(2, ST77XX_WHITE, "CPU %d MHz", (int)ESP.getCpuFreqMHz());
  line(3, ST77XX_WHITE, "Flash %u MB  %u MHz", (unsigned)(ESP.getFlashChipSize() / (1024u * 1024u)),
       (unsigned)(ESP.getFlashChipSpeed() / 1000000u));
  line(4, ST77XX_WHITE, "PSRAM %u MB free %u KB", (unsigned)(ESP.getPsramSize() / (1024u * 1024u)),
       (unsigned)(ESP.getFreePsram() / 1024u));
  line(5, ST77XX_WHITE, "Heap free %u KB", (unsigned)(ESP.getFreeHeap() / 1024u));
  line(6, ST77XX_WHITE, "Uptime %lu s", (unsigned long)(millis() / 1000));
  line(7, esp_reset_reason() == ESP_RST_BROWNOUT || esp_reset_reason() == ESP_RST_PANIC ? ST77XX_RED : ST77XX_WHITE,
       "Reset: %s", resetName(esp_reset_reason()));
  line(8, ST77XX_WHITE, "MAC %02X:%02X:%02X:%02X:%02X:%02X", (uint8_t)m, (uint8_t)(m >> 8), (uint8_t)(m >> 16),
       (uint8_t)(m >> 24), (uint8_t)(m >> 32), (uint8_t)(m >> 40));
  line(9, GREY, "Built %s", __DATE__);
  line(10, GREY, "      %s", __TIME__);
  line(12, GREY, "hold OK 1 s = menu");
}

void enterSys() {
  line(0, ST77XX_CYAN, "System info");
  drawSys();
  Serial.printf("[HW] INFO %s rev %d, flash %u MB, PSRAM %u MB, heap %u KB, reset: %s\n", ESP.getChipModel(),
                (int)ESP.getChipRevision(), (unsigned)(ESP.getFlashChipSize() / (1024u * 1024u)),
                (unsigned)(ESP.getPsramSize() / (1024u * 1024u)), (unsigned)(ESP.getFreeHeap() / 1024u),
                resetName(esp_reset_reason()));
}

void tickSys() {
  static uint32_t last = 0;
  if (millis() - last >= 1000) {
    last = millis();
    drawSys();
  }
}

// ================= Page switching =================
void goPage(Page p) {
  page = p;
  tft.fillScreen(ST77XX_BLACK);
  Serial.printf("[HW] INFO page %d %s\n", (int)p, p == P_MENU ? "menu" : ITEM[p - 1]);
  switch (p) {
    case P_MENU: drawMenu(); break;
    case P_AUTO: runAuto(); break;
    case P_BTN: enterButtons(); break;
    case P_TFT: drawPattern(patIdx); break;
    case P_HX: enterHx(); break;
    case P_MAX: enterMax(); break;
    case P_AMP: enterAmp(); break;
    case P_I2C: scanI2c(); break;
    case P_WIFI: scanWifi(); break;
    case P_SYS: enterSys(); break;
  }
}

void serialCmds() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '1' && c <= '9') goPage((Page)(c - '0'));
    else if (c == 'm' || c == '0') goPage(P_MENU);
  }
}

// ================= Setup and loop =================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("\n[HW] INFO VitalFlow hardware menu test, built %s %s\n", __DATE__, __TIME__);
  Serial.printf("[HW] INFO TFT RST%d DC%d CS%d MOSI%d SCLK%d | I2C SDA%d SCL%d | HX711 DT%d SCK%d | I2S BCLK%d LRC%d DOUT%d | BTN %d %d %d\n",
                TFT_RST, TFT_DC, TFT_CS, TFT_MOSI, TFT_SCLK, I2C_SDA, I2C_SCL, HX711_DT, HX711_SCK, I2S_BCLK,
                I2S_LRC, I2S_DOUT, BTN_UP, BTN_DOWN, BTN_SELECT);

  for (int i = 0; i < 3; i++) pinMode(B[i].pin, INPUT_PULLUP);
  delay(20);
  for (int i = 0; i < 3; i++)
    if (digitalRead(B[i].pin) == LOW)
      Serial.printf("[HW] WARN %s reads LOW at boot with no press: stuck or shorted?\n", B[i].name);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(TFT_TAB);
  tft.setRotation(TFT_ROT);
  tft.fillScreen(ST77XX_BLACK);
  line(0, ST77XX_CYAN, "VitalFlow HW test");
  line(2, ST77XX_WHITE, "starting ...");
  Serial.println("[HW] INFO TFT started: confirm the screen shows text");

  pinMode(HX711_SCK, OUTPUT);
  digitalWrite(HX711_SCK, LOW);
  pinMode(HX711_DT, INPUT_PULLUP);

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);

  ampOk = ampInit();
  Serial.println(ampOk ? "[HW] PASS amp I2S driver started" : "[HW] FAIL amp I2S driver did not start");

  goPage(P_MENU);
  Serial.println("[HW] INFO ready. Use UP/DOWN/OK, or type 1-9 here. m = menu.");
}

void loop() {
  buttonsUpdate();
  serialCmds();
  if (page != P_MENU && evOkLong) {  // hold OK = back to the menu from any test
    goPage(P_MENU);
    return;
  }
  switch (page) {
    case P_MENU:
      if (evUp) {
        menuSel = (menuSel + 8) % 9;
        drawMenu();
      }
      if (evDown) {
        menuSel = (menuSel + 1) % 9;
        drawMenu();
      }
      if (evOkShort) goPage((Page)(menuSel + 1));
      break;
    case P_AUTO:
      if (evOkShort) runAuto();
      break;
    case P_BTN: tickButtons(); break;
    case P_TFT: tickPattern(); break;
    case P_HX: tickHx(); break;
    case P_MAX: tickMax(); break;
    case P_AMP: tickAmp(); break;
    case P_I2C:
      if (evOkShort) scanI2c();
      break;
    case P_WIFI:
      if (evOkShort) scanWifi();
      break;
    case P_SYS: tickSys(); break;
  }
}
