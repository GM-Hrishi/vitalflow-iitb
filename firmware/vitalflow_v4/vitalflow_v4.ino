/*
 * VitalFlow — ESP32-S3-WROOM-1 N16R8 firmware v4
 * A watchful eye on every drip.
 *
 * BUILD: flash over the board's COM (UART bridge) port, not the native USB port,
 * and keep "USB CDC On Boot" = Disabled, so GPIO20 stays free for I2S BCLK.
 * Before building, copy your own git-ignored secrets.h into this folder (fields in
 * secrets.example.h).
 *
 * New in v4, on top of v3:
 *   rules.h           alarm rules ported from the dashboard, work with no network
 *   settings_store.h  settings in NVS namespace "vitalflow", changed only on the unit
 *   menu.h            settings menu (long-press SELECT), drawn in this file
 *   infusion.h        infusion timer, dose volume and dose count (NVS "vfinf"
 *                     via infusion_store.h), Infusion screen, Home footer
 *   wifi_select.h     Wi-Fi list and choice among the saved networks (netTask
 *                     scans and connects; last good network in NVS "vfwifi")
 *   vitals on/off     NVS "vfvit": off shuts the MAX30102 down, no HR/SpO2,
 *                     no vitals alarms, rows read "off" (TFT, serial, web)
 *   flow_estimate.h   the regression flow estimate, moved out of this file
 *                     unchanged so it can be PC-tested (feeds the flow alarms)
 *   flow_events.h     unusual flow events (fast, slow, stalled, jump): banner,
 *                     sound, Events screen, events_log.h on FFat, uploaded to
 *                     events/<bed>; serial "flow sim ..." injects test input
 *   sync_merge.h      website sync: netTask polls control/<bed> every 4 s,
 *                     loop() applies newer copies (last write wins), the live
 *                     PUT mirrors infusion, wifiSsid, rssi (stamps: sync_store.h)
 *   local_web.h       read-only bedside page, also reachable by LAN IP
 * With nothing stored in NVS the unit behaves like v3, plus the new screens, page,
 * payload fields and the FLOW STOPPED banner. Open items: FIRMWARE_QUESTIONS.md.
 *
 * Unchanged identifiers: DATABASE_URL, Firebase paths,
 * device ids.
 *
 * Rewritten from measured facts (docs/hardware/HARDWARE_FACTS.md, 2026-10-08):
 *
 *   LOAD CELL (HX711, Rob Tillaart library 0.6.5)
 *   - Calibrated on the real cell: -246.6 raw counts per gram (load makes the
 *     raw value MORE negative). The old 287836.24 factor was counts per KG with
 *     the wrong sign, which is why the dashboard saw ~0 / negative "grams".
 *   - Empty 100 mL bottle = 16.0 g, so fluid = gross - 16.0 g, 1.005 g/mL.
 *   - The HX711 runs at ~10.9 samples/s. A sample is read ONLY after
 *     is_ready() says so, so read() can never block (the library's read()
 *     spins forever if DT or SCK is unplugged).
 *   - Disconnect detection, as measured:
 *       DT or SCK unplugged -> is_ready() stays false  -> offline after 600 ms
 *       VCC unplugged       -> is_ready() true, raw = 0 -> offline after 3 zeros
 *     The old firmware flagged "offline" on a single not-ready poll, which
 *     flapped 4 times in 45 s with nothing touched.
 *   - Tare once at boot (the hook is always empty at power-on). Keep the hook
 *     empty until the screen says "Tare OK".
 *   - Flow rate = least-squares slope of fluid weight over the last 60 s.
 *
 *   PULSE OXIMETER (MAX30102, SparkFun 1.1.2)
 *   - Config (0x1F,4,3,400,411,4096) = 50 samples/s (closest to the watch).
 *     Pairs are averaged to the 25 sps the SpO2 algorithm assumes (FreqS = 25).
 *   - Finger-off is debounced (1 s); a shorter dip is a slip, not a removal.
 *   - Motion (IR jump or DC shift) pauses beat timing and the SpO2 window;
 *     the last good HR/SpO2 is held for up to 8 s and "signal" says why.
 *   - Every FIFO sample is processed exactly once. Beat intervals are counted
 *     in samples (immune to FIFO batching jitter); HR = median of the last 5
 *     accepted beats.
 *   - SpO2 runs every second on a rolling 4 s window of the SAME samples, so
 *     there is no blocking 8 s burst and no lost beats. (The old burst read
 *     red and IR from different samples.)
 *   - Unplug detection: part ID is checked every second.
 *
 *   FIREBASE
 *   - PUT beds/<BED_ID> every second from its own task, over one reused TLS
 *     connection, so the screen and the scale never freeze during a push.
 *   - sensorOnline now means "load cell connected and reading" (it used to be
 *     "finger on the sensor", which made the dashboard show Offline whenever
 *     nobody was touching the clip).
 *   - lastUpdated is real epoch milliseconds (was whole seconds).
 *   - dropsPerMin and severity are NOT sent: the dashboard derives both.
 *
 *   OFFLINE: 1 Hz log on the FAT partition (offline_log.h), backfilled to
 *   history/<bed> with exact NTP-anchored times; hotspot page VitalFlow-<bed>
 *   at http://192.168.4.1 (local_web.h). Rhythm model + patient baseline +
 *   possible-unresponsive rule in vitals_ml.h.
 *
 * Alert-only: the unit warns staff and never physically intervenes in the infusion.
 * Not in this build: battery monitoring.
 *
 * Board settings (Arduino IDE / arduino-cli):
 *   ESP32S3 Dev Module, PSRAM: OPI, Flash: 16MB, Partition: 16M Flash (3MB APP/9.9MB FATFS),
 *   USB CDC On Boot: Disabled, Upload Mode: UART0. Port COM3 (CH343).
 *   FQBN esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=default,UploadMode=default
 *
 * Libraries: HX711 by Rob Tillaart (0.6.5), SparkFun MAX3010x (1.1.2),
 * Adafruit GFX (1.12.6), Adafruit ST7735 and ST7789 (1.11.0), ESP32 core 3.3.12.
 */

#include <Wire.h>
#include <SPI.h>
#include <HX711.h>
#include "MAX30105.h"
#include "heartRate.h"
#include "spo2_algorithm.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <driver/i2s.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include "vitals_ml.h"
#include "pulse_detector.h"
#include "offline_log.h"
#include "rules.h"
#include "settings_store.h"
#include "menu.h"
#include "infusion_store.h"
#include "sync_store.h"
#include "flow_estimate.h"
#include "flow_events.h"
#include "bottle_state.h"
#include "voice_repeat.h"  // enum SayId, banner -> phrase, 5 s repeat
#include <sys/time.h>

// Spoken alerts are optional. voice_clips.h is generated by
// firmware/voice_alerts_test/make_voice_clips.py and is git-ignored: copy it into this
// folder. Without it the unit keeps its beeps exactly as before.
#if defined(__has_include)
#if __has_include("voice_clips.h")
#include "voice_clips.h"
#define HAVE_VOICE 1
#endif
#endif
#ifndef HAVE_VOICE
#define HAVE_VOICE 0
#endif

// ================= Pins (locked, all tested) =================
#define TFT_CS    10
#define TFT_DC    6
#define TFT_RST   5
#define TFT_SCLK  12
#define TFT_MOSI  11
#define I2C_SDA   38
#define I2C_SCL   39
#define HX711_DT  40
#define HX711_SCK 41
#define I2S_BCLK  20
#define I2S_LRC   21
#define I2S_DOUT  47
#define BTN_UP     4   // buttons: other side to GND, INPUT_PULLUP
#define BTN_DOWN   42
#define BTN_SELECT 2

// ================= WiFi / Firebase =================
#include "wifi_select.h"  // struct WifiNet, used by secrets.h
#include "secrets.h"  // WIFI_NETS, DATABASE_URL, DATABASE_SECRET, AP_PASSWORD (git-ignored)
#ifndef SECRETS_HAS_WIFI_NETS
// Old secrets.h (one network, no URL): behave exactly as before.
const char *DATABASE_URL = "https://your-project-default-rtdb.asia-southeast1.firebasedatabase.app";
const WifiNet WIFI_NETS[] = {{WIFI_SSID, WIFI_PASSWORD}};
#endif
const uint8_t WIFI_NETS_COUNT = sizeof(WIFI_NETS) / sizeof(WIFI_NETS[0]);
static_assert(sizeof(WIFI_NETS) / sizeof(WIFI_NETS[0]) <= 6, "secrets.h: at most 6 saved networks");
const char *BED_ID = "bed-01";

// Pushes go back-to-back over one kept-alive TLS connection, at most this often.
const uint32_t PUSH_INTERVAL_MS = 300;
#define LIVE_JSON_CAP 1536  // buildLiveJson() buffers: room for cfg, alarms, ip, infusion, wifiSsid
const uint32_t CONTROL_POLL_MS = 4000;  // GET control/<bed>

// ================= Load cell (measured 2026-10-08) =================
// Scale factor, the only copy in this sketch. Load makes raw MORE negative, so it is
// negative on purpose. From the 2026-12-07 run with a known mass: an iPhone 14 Pro (206 g
// per Apple) in a bag zeroed first gave -246.46 and -246.75, fit -246.60 (0.1 % apart).
// This replaces -255.85 (2026-10-08), which assumed exactly 100.5 g of fluid in the 100 mL
// bottle. The dashboard shows this value from HX711_CALIBRATION in src/lib/constants.js:
// update both together.
const float HX_COUNTS_PER_GRAM = -246.6f;
// Two-point calibration, stored in NVS "dtcfg" (serial "cal empty" / "cal full"):
// empty = empty bottle + empty tube (0 %), full = full bottle + tube (100 %).
float calEmptyG = 16.0f;                     // default: empty 100 mL bottle, no tube
float calFullG = 116.5f;                     // default: full 100 mL bottle, no tube
const float FLUID_DENSITY_G_PER_ML = 1.005f; // saline
const float NO_BOTTLE_BELOW_G = 10.0f;      // empty hook drifted to 7.2 g (2026-10-09); empty bottle ~16 g
const float EMPTY_AT_PCT = 5.0f;             // at or below 5 % of the volume = empty; drift floor and debounce in rules.h
const float BOTTLE_SWAP_JUMP_G = 15.0f;      // weight jumping up this much = new bottle

const uint32_t HX_NOT_READY_LIMIT_MS = 600;  // normal gap is ~93 ms at 10.9 sps
const uint8_t HX_ZERO_LIMIT = 3;             // raw == 0 three times = power lost
const uint8_t HX_TARE_SAMPLES = 20;          // ~2 s at 10.9 sps
const uint8_t HX_MEDIAN_N = 5;
const uint8_t HX_DISCARD_AFTER_RECONNECT = 3;

// FLOW_WINDOW_S, FLOW_MIN_POINTS, FLOW_MIN_DROP_G, FLOW_HOLD_MS: flow_estimate.h.
// Weight change over the window smaller than this is drift, not flow.
// Drift test: a still, empty (rigid) bottle wandered 7.3..17.5 g in 90 s.
// With a 120 s window this hides flows below ~240 mL/hr on the current rig.
const float FLOW_NOISE_G = 8.0f;            // (old fixed gate, kept for reference)
// Measured: right after hanging, the reading settles/creeps by several grams,
// which the regression saw as ~400 mL/hr. Ignore that period.
const uint32_t BOTTLE_SETTLE_MS = 10000;

// ================= Pulse oximeter =================
const uint32_t FINGER_THRESHOLD = 30000;     // no finger ~500, finger ~100000
// (0x1F,4,3,400,411,4096): measured 50.1 sps, and the closest config to the
// smartwatch on the bench (71 vs 67 bpm). Beat timing resolution 20 ms.
const float MAX_SPS = 50.0f;
const uint8_t SPO2_DECIMATE = 2;             // average pairs -> the 25 sps the SpO2 algorithm assumes
const uint8_t MAX_PART_ID = 0x15;
const uint8_t HR_KEEP = 5;
const uint32_t HR_STALE_MS = 5000;           // no accepted beat this long -> HR not current
const uint32_t VITALS_HOLD_MS = 8000;
const uint32_t SPO2_FRESH_MS = 3000;        // SpO2 recomputed within this = current, for the unresponsive rule        // last good HR/SpO2 shown this long through motion or dropouts
const uint16_t FINGER_ON_SAMPLES = 10;       // 0.2 s above threshold = finger placed
const uint16_t FINGER_OFF_SAMPLES = 50;      // 1 s below threshold = finger removed (shorter = a slip)
// Motion: the pulse moves IR by ~0.1% of DC per sample at 50 sps; a moving
// finger jumps by percents. Thresholds from the bench wiggle test.
const float MOTION_JUMP_FRAC = 0.015f;       // sample-to-sample jump vs DC
const float MOTION_DRIFT_FRAC = 0.06f;       // fast DC vs ~2 s DC baseline
const uint16_t MOTION_HOLD_SAMPLES = 75;     // stay in "motion" 1.5 s after it settles
const int HR_LOW = 50, HR_HIGH = 120, SPO2_LOW = 92;

enum Signal : uint8_t { SIG_OFFLINE, SIG_NO_FINGER, SIG_ACQUIRING, SIG_OK, SIG_MOTION };
const char *signalName(uint8_t s) {
  switch (s) {
    case SIG_NO_FINGER: return "no-finger";
    case SIG_ACQUIRING: return "acquiring";
    case SIG_OK: return "ok";
    case SIG_MOTION: return "motion";
    default: return "offline";
  }
}

// ================= Audio =================
#define SAMPLE_RATE 16000
#define BEEP_AMPLITUDE 30000  // near full scale: loud enough for a ward (and a stage)
const uint32_t EMPTY_ALARM_REPEAT_MS = 20000;

// ================= Shared state =================
struct State {
  // load cell
  bool hxConnected;
  bool tared;
  bool bottlePresent;
  float grossG;          // bottle + fluid on the hook
  float fluidMl;
  float capacityMl;
  float percent;
  bool bottleEmpty;
  float flowMlPerHr;
  // pulse oximeter
  bool maxConnected;
  bool vitalsOn;         // false: switched off on purpose (not a fault), sensor shut down
  bool finger;
  int hr;
  bool hrValid;
  int spo2;
  bool spo2Valid;
  uint8_t signal;        // Signal
  uint32_t lastMotionMs; // last finger movement (millis)
  uint32_t fingerSinceMs;
  VitalsOutputs ml;      // rhythm model, patient baseline, unresponsive rule
  // network
  bool wifi;
  bool timeSynced;
  int lastHttp;
  char ip[16];           // LAN IP, empty while there is no WiFi
  char wifiSsid[33];     // joined network, empty while there is no WiFi
  int rssi;
  uint32_t cloudOkMs;    // millis() of the last PUT answered 200, 0 = never
  // infusion mirror for the live PUT, copied by loop() (which owns the course)
  struct {
    InfState state;
    uint32_t elapsedSec, rev;
    uint64_t startedAt, updatedAt;
    uint16_t doseVolumeMl;
    uint8_t dosesTotal, dosesDone;
    bool byWeb;
  } infSnap;
  // settings and alarm engine
  Config cfg;
  AlarmSet alarms;
  // last website hardware test acted on (docs/CONTRACT.md "Hardware test"); 0 = none yet
  uint32_t testAckN;
  const char *testAckR;  // "done" | "no-voice" | "busy" (string literals only)
};
State g = {};
bool cfgWarning = false;  // NVS read or write failed: shown small on the TFT
Infusion inf;             // infusion course: owned by loop() (menu, footer, NVS)
int8_t bannerEventType = -1;      // last unusual flow event: on the banner for a minute
uint32_t bannerEventMs = 0;

// Wi-Fi (wifi_select.h). netTask owns scanning and connecting; the Wi-Fi screen
// only sets the requests and reads the list. All of it under LOCK.
enum WifiScanState : uint8_t { WS_NONE, WS_SCANNING, WS_DONE, WS_FAILED };
WifiEntry wifiList[WIFI_LIST_MAX];
uint8_t wifiListN = 0;
uint8_t wifiScanState = WS_NONE;
uint32_t wifiListSeq = 0;          // bumps on every new list
bool wifiScanRequest = false;      // from the Wi-Fi screen
bool wifiJoinRequest = false;
WifiEntry wifiJoinEntry;
char wifiLastGood[33] = "";        // NVS "vfwifi"/"last"; written by loop()

// Website sync (sync_merge.h). netTask fills the inbox under LOCK; loop() owns
// the stamps and applies the inbox.
SyncMeta metaInf = {}, metaCfg = {}, metaVit = {};
ControlSnapshot ctlInbox, ctlLast;  // newest unapplied poll / newest poll (for "sync status")
bool ctlFresh = false;
int ctlLastCode = 0;                // HTTP code of the last poll
uint32_t ctlLastMs = 0;             // millis() of the last poll
VitalsBrain brain;                  // owned by vitalsTask after setup()
volatile uint8_t simMode = SIM_OFF; // serial "sim ..." demo injection
volatile bool baselineResetRequested = false;
volatile uint32_t beatDetections = 0; // debug: beat detector hits
volatile bool rawStream = false;       // serial "raw on": R,<idx>,<ir>,<red>,<beat>,<moving> per sample
OfflineLog logbook;                 // 1 Hz flash log + history backfill
#include "events_log.h"
EventsLog eventsLog;                // unusual flow events (flow_events.h)
#include "local_web.h"              // hotspot dashboard (needs logbook)
SemaphoreHandle_t stateMutex;

#define LOCK() xSemaphoreTake(stateMutex, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(stateMutex)

HX711 scale;
MAX30105 particleSensor;
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// Declared up front: Arduino's auto-prototypes skip functions with default arguments.
void showBootStatus(const char *title, const String &subtitle, uint16_t color = ST77XX_WHITE);

// =====================================================================
// Audio
// =====================================================================
void startVoice();

void setupSpeaker() {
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
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
  startVoice();
}

// Serial "mute on|off" silences the buzzer and the spoken alerts (saved in NVS). Screen, website
// and hotspot alarms are unaffected.
bool buzzerMuted = false;

void setMuted(bool on) {
  buzzerMuted = on;
  Preferences p;
  p.begin("dtcfg", false);
  p.putBool("mute", on);
  p.end();
}

void toneRaw(int freqHz, int durationMs, int amp) {
  int total = (SAMPLE_RATE * durationMs) / 1000;
  int16_t buf[256 * 2];
  float phase = 0;
  int sent = 0;
  while (sent < total) {
    int chunk = min(256, total - sent);
    for (int i = 0; i < chunk; i++) {
      int16_t s = (sinf(phase) >= 0) ? amp : -amp;
      buf[i * 2] = s;
      buf[i * 2 + 1] = s;
      phase += 2.0f * PI * freqHz / SAMPLE_RATE;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    size_t w;
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    sent += chunk;
  }
}

void playTone(int freqHz, int durationMs) {
  if (buzzerMuted) return;
  toneRaw(freqHz, durationMs, BEEP_AMPLITUDE);
}

void playSilence(int durationMs) {
  int total = (SAMPLE_RATE * durationMs) / 1000;
  int16_t buf[256 * 2] = {0};
  int sent = 0;
  while (sent < total) {
    int chunk = min(256, total - sent);
    size_t w;
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    sent += chunk;
  }
}

// ---- Spoken alerts. SayId is in voice_repeat.h, same order as PHRASES in make_voice_clips.py (checked below).
const int VOICE_GAIN_PCT = 100;  // 1..150; the amp clips above 100, raise in small steps
volatile bool speakerTesting = false;  // speaker test running: alerts are dropped so they cannot mix in

#if HAVE_VOICE
static_assert(VOICE_RATE == SAMPLE_RATE, "voice clips must match the I2S sample rate");
static_assert(VOICE_CLIP_COUNT >= 11, "voice_clips.h must hold the 11 phrases (a 12th, no_bottle, is optional)");
static_assert((int)VC_FLUID_LOW == (int)SAY_FLUID_LOW && (int)VC_UNRESPONSIVE == (int)SAY_UNRESPONSIVE &&
                  (int)VC_HR_LOW == (int)SAY_HR_LOW && (int)VC_BAG_DISTURBED == (int)SAY_BAG_DISTURBED,
              "voice_clips.h phrase order changed");

QueueHandle_t sayQueue = NULL;

// Plays one phrase straight to the amp (ignores mute; the callers check it).
void playClip(uint8_t id) {
  int16_t buf[256 * 2];
  const VoiceClip &c = VOICE_CLIPS[id];
  Serial.printf("[VOX] %s\n", c.text);
  uint32_t done = 0;
  while (done < c.n) {
    uint32_t chunk = c.n - done;
    if (chunk > 256) chunk = 256;
    for (uint32_t i = 0; i < chunk; i++) {
      int32_t v = ((int32_t)c.data[done + i] * VOICE_GAIN_PCT) / 100;
      if (v > 32767) v = 32767;
      if (v < -32768) v = -32768;
      buf[2 * i] = (int16_t)v;
      buf[2 * i + 1] = (int16_t)v;
    }
    size_t w;
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    done += chunk;
  }
}

// Plays queued phrases one at a time, so the main loop never waits on the speaker.
void speakerTask(void *arg) {
  uint8_t id;
  for (;;) {
    if (xQueueReceive(sayQueue, &id, portMAX_DELAY) != pdTRUE) continue;
    bool test = id & 0x80;  // a phrase asked for from the website plays even when muted
    id &= 0x7F;
    if ((!test && buzzerMuted) || speakerTesting || id >= VOICE_CLIP_COUNT) continue;
    playClip(id);
  }
}
#endif

void startVoice() {
#if HAVE_VOICE
  sayQueue = xQueueCreate(4, sizeof(uint8_t));
  if (sayQueue && xTaskCreatePinnedToCore(speakerTask, "voice", 6144, NULL, 1, NULL, 1) == pdPASS) {
    Serial.printf("Voice alerts on: %u phrases.\n", (unsigned)VOICE_CLIP_COUNT);
    return;
  }
  sayQueue = NULL;
#endif
  Serial.println("Voice alerts off (no voice_clips.h in this folder): beeps only.");
}

// Is a voice available? The old alert call sites ask this through sayAlert(): true means "the voice
// speaks it, do not beep", false means beep as before. With voice the phrase itself comes from
// voiceFromBanner() below, which follows the banner on the screen and repeats every 5 s.
bool sayAlert(uint8_t) {
#if HAVE_VOICE
  return sayQueue != NULL;
#else
  return false;
#endif
}

// Queues a phrase unless muted or a speaker test runs. A clip missing from voice_clips.h (the
// optional no_bottle one) is replaced by "Check the bag". A full queue drops the phrase.
void voiceQueue(uint8_t id) {
  (void)id;
#if HAVE_VOICE
  if (!sayQueue || buzzerMuted || speakerTesting) return;
  if (id >= VOICE_CLIP_COUNT) id = SAY_BAG_DISTURBED;
  xQueueSend(sayQueue, &id, 0);
#endif
}

// Called by drawBanner() on every pass: the event on the screen is spoken at once, then every 5 s.
void voiceFromBanner(const String &text) {
  static VoiceRepeater repeater;
  uint8_t id = repeater.update(millis(), sayForBanner(text.c_str()));
  if (id != SAY_NONE) voiceQueue(id);
}

// Website test: queues one phrase to play once, even when muted. Returns the result for testAck.
const char *sayTestRun(uint8_t id) {
#if HAVE_VOICE
  if (!sayQueue) return "no-voice";
  if (speakerTesting) return "busy";
  uint8_t marked = id | 0x80;
  return xQueueSend(sayQueue, &marked, 0) == pdTRUE ? "done" : "busy";
#else
  return "no-voice";
#endif
}

void playAlertEmptyBottle() {
  if (sayAlert(SAY_BAG_EMPTY)) return;
  playTone(1000, 150);
  playSilence(100);
  playTone(1500, 150);
  playSilence(50);
}

void playAlertVitals(uint8_t sayId) {
  if (sayAlert(sayId)) return;
  for (int i = 0; i < 3; i++) {
    playTone(1200, 90);
    playSilence(70);
  }
}

void playAlertShort(uint8_t sayId) {
  if (sayAlert(sayId)) return;
  playTone(1200, 80);
}

// ---- Speaker test: serial "spk" (about 30 s) or "spk long" (60 s on/off), or hold SELECT while
// powering on (repeats on the screen until reset). Ignores the saved mute setting. Every step
// prints its number, so you can say which ones you heard.
void speakerStep(bool screen, int n, int total, const char *label) {
  Serial.printf("[SPK] %d/%d %s\n", n, total, label);
  if (screen) {
    char line[40];
    snprintf(line, sizeof(line), "%d/%d %s", n, total, label);
    showBootStatus("SPEAKER TEST", line, ST77XX_YELLOW);
  }
}

void speakerTest(bool longRun, bool screen) {
  speakerTesting = true;
#if HAVE_VOICE
  if (sayQueue) xQueueReset(sayQueue);
#endif
  vTaskDelay(pdMS_TO_TICKS(1800));  // lets a phrase that was already playing finish (longest is 1.4 s)
  Serial.printf("[SPK] start: muted=%s, voice=%s, beep level %d of 32767\n", buzzerMuted ? "YES (alerts are silent, type mute off)" : "no",
                HAVE_VOICE ? "compiled in" : "not compiled in", BEEP_AMPLITUDE);
  if (longRun) {
    for (int i = 1; i <= 20; i++) {
      speakerStep(screen, i, 20, "1 kHz on 2 s, off 1 s");
      toneRaw(1000, 2000, BEEP_AMPLITUDE);
      playSilence(1000);
    }
  } else {
    int total = 5;
#if HAVE_VOICE
    total += VOICE_CLIP_COUNT;
#endif
    speakerStep(screen, 1, total, "1 kHz full 2 s");
    toneRaw(1000, 2000, BEEP_AMPLITUDE);
    playSilence(500);
    speakerStep(screen, 2, total, "1 kHz quarter 2 s");
    toneRaw(1000, 2000, BEEP_AMPLITUDE / 4);
    playSilence(500);
    speakerStep(screen, 3, total, "sweep 300-3000 Hz");
    for (int f = 300; f <= 3000; f += 100) toneRaw(f, 100, BEEP_AMPLITUDE);
    playSilence(500);
    speakerStep(screen, 4, total, "empty-bottle beep");
    toneRaw(1000, 150, BEEP_AMPLITUDE);
    playSilence(100);
    toneRaw(1500, 150, BEEP_AMPLITUDE);
    playSilence(500);
    speakerStep(screen, 5, total, "vitals beeps");
    for (int i = 0; i < 3; i++) {
      toneRaw(1200, 90, BEEP_AMPLITUDE);
      playSilence(70);
    }
    playSilence(500);
#if HAVE_VOICE
    for (uint8_t i = 0; i < VOICE_CLIP_COUNT; i++) {
      speakerStep(screen, 6 + i, total, VOICE_CLIPS[i].text);
      playClip(i);
      playSilence(700);
    }
#else
    Serial.println("[SPK] voice phrases skipped: no voice_clips.h in this folder");
#endif
  }
  speakerTesting = false;
  Serial.println("[SPK] done");
}

// ---- Status LED: the board's RGB LED (WS2812) mirrors the banner on the screen.
// red blinking = critical, orange = caution, purple = unusual flow event, white = taring or
// no bottle, blue = no Wi-Fi, green = all OK. Test: serial "led", or hold SELECT at power-on.
// GPIO48 is the LED on ESP32-S3-DevKitC-1 v1.0; v1.1 wires it to GPIO38, which is the I2C
// SDA here, so on such a board this LED stays dark by design (do not drive GPIO38).
#define LED_PIN 48
const uint8_t LED_LEVEL = 64;  // 0..255: the LED is very bright at full level
enum LedStatus : uint8_t { LS_OFF, LS_OK, LS_SETUP, LS_WIFI, LS_EVENT, LS_CAUTION, LS_CRITICAL };
uint8_t ledStatus = LS_OFF;
uint32_t ledKey = 0xFFFFFFFF;  // last colour written, so the LED is only touched on a change

void ledColor(uint8_t r, uint8_t g, uint8_t b) {
  r = (uint16_t)r * LED_LEVEL / 255;
  g = (uint16_t)g * LED_LEVEL / 255;
  b = (uint16_t)b * LED_LEVEL / 255;
  uint32_t key = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  if (key == ledKey) return;
  ledKey = key;
  neopixelWrite(LED_PIN, r, g, b);
}

// Called from drawBanner(), so the LED always matches the banner colour and text.
void ledFromBanner(const String &text, uint16_t color) {
  if (color == ST77XX_RED) ledStatus = LS_CRITICAL;
  else if (color == ST77XX_YELLOW) ledStatus = LS_SETUP;
  else if (color == ST77XX_ORANGE)
    ledStatus = text.startsWith("NO WIFI") ? LS_WIFI : text.startsWith("Unusual flow") ? LS_EVENT : LS_CAUTION;
  else ledStatus = LS_OK;
}

uint32_t ledTestUntil = 0;  // millis() until which a website test colour owns the LED; 0 = none

// Website test: one colour, steady, for 5 s. Same order as TEST_LED_IDS in sync_merge.h.
void ledShowTest(uint8_t idx) {
  static const uint8_t RGB[6][3] = {{255, 0, 0}, {255, 40, 0}, {140, 0, 255}, {255, 255, 255}, {0, 0, 255}, {0, 255, 0}};
  if (idx >= 6) return;
  ledColor(RGB[idx][0], RGB[idx][1], RGB[idx][2]);
  ledTestUntil = millis() + 5000;
  if (!ledTestUntil) ledTestUntil = 1;
}

// Every pass of loop(): writes the LED only when its colour changes (critical blinks 300 ms on / 300 ms off).
void ledService() {
  if (ledTestUntil) {
    if ((int32_t)(millis() - ledTestUntil) < 0) return;  // test colour showing; a critical alarm waits at most 5 s
    ledTestUntil = 0;
    ledKey = 0xFFFFFFFF;  // forces a write of the current status colour below
  }
  switch (ledStatus) {
    case LS_OK: ledColor(0, 255, 0); break;
    case LS_SETUP: ledColor(255, 255, 255); break;
    case LS_WIFI: ledColor(0, 0, 255); break;
    case LS_EVENT: ledColor(140, 0, 255); break;
    case LS_CAUTION: ledColor(255, 40, 0); break;
    case LS_CRITICAL:
      if ((millis() / 300) % 2 == 0) ledColor(255, 0, 0);
      else ledColor(0, 0, 0);
      break;
    default: ledColor(0, 0, 0);
  }
}

void ledStep(bool screen, int n, int total, const char *label) {
  Serial.printf("[LED] %d/%d %s\n", n, total, label);
  if (screen) {
    char line[40];
    snprintf(line, sizeof(line), "%d/%d %s", n, total, label);
    showBootStatus("LED TEST", line, ST77XX_YELLOW);
  }
}

void ledTest(bool screen) {
  ledTestUntil = 0;  // a website colour still being held must not outlive this test
  Serial.printf("[LED] start: GPIO%d, level %d of 255. Watch the small RGB LED on the board.\n", LED_PIN, LED_LEVEL);
  ledStep(screen, 1, 9, "pure RED");
  ledColor(255, 0, 0);
  delay(1200);
  ledStep(screen, 2, 9, "pure GREEN");
  ledColor(0, 255, 0);
  delay(1200);
  ledStep(screen, 3, 9, "pure BLUE");
  ledColor(0, 0, 255);
  delay(1200);
  ledStep(screen, 4, 9, "critical: red blinking");
  for (int i = 0; i < 5; i++) {
    ledColor(255, 0, 0);
    delay(300);
    ledColor(0, 0, 0);
    delay(300);
  }
  ledStep(screen, 5, 9, "caution: orange");
  ledColor(255, 40, 0);
  delay(2000);
  ledStep(screen, 6, 9, "flow event: purple");
  ledColor(140, 0, 255);
  delay(2000);
  ledStep(screen, 7, 9, "no bottle: white");
  ledColor(255, 255, 255);
  delay(2000);
  ledStep(screen, 8, 9, "no Wi-Fi: blue");
  ledColor(0, 0, 255);
  delay(2000);
  ledStep(screen, 9, 9, "all OK: green");
  ledColor(0, 255, 0);
  delay(2000);
  ledColor(0, 0, 0);
  ledKey = 0xFFFFFFFF;  // ledService() writes the real status again on the next pass
  Serial.println("[LED] done. Dark the whole time = the LED is not on GPIO48 on this board.");
}

// =====================================================================
// Load cell (Core 1, called from loop)
// =====================================================================
int32_t hxOffset = 0;
int64_t tareSum = 0;
uint8_t tareCount = 0;
int32_t medBuf[HX_MEDIAN_N];
uint8_t medCount = 0, medPos = 0;
uint8_t zeroRun = 0;
uint8_t discardLeft = 0;
uint32_t lastReadyMs = 0;

FlowEstimator flowEst;        // flow_estimate.h
uint32_t lastFlowSampleMs = 0;
float lastFlowGross = NAN;
uint32_t settleUntilMs = 0;

void resetFlow() {
  flowEst.clear(millis());
  lastFlowGross = NAN;
  settleUntilMs = millis() + BOTTLE_SETTLE_MS;
}

int32_t medianRaw() {
  int32_t tmp[HX_MEDIAN_N];
  for (uint8_t i = 0; i < medCount; i++) tmp[i] = medBuf[i];
  for (uint8_t i = 1; i < medCount; i++) {
    int32_t v = tmp[i];
    int8_t j = i - 1;
    while (j >= 0 && tmp[j] > v) { tmp[j + 1] = tmp[j]; j--; }
    tmp[j + 1] = v;
  }
  return tmp[medCount / 2];
}

BottleTracker bottleTrack;  // told apart: bottle lifted off vs bottle ran empty (bottle_state.h)

void markHxOffline(const char *why) {
  bool was;
  LOCK();
  was = g.hxConnected;
  g.hxConnected = false;
  UNLOCK();
  if (was) Serial.printf("HX711 offline: %s\n", why);
  medCount = 0;
  medPos = 0;
  zeroRun = 0;
  bottleTrack.reset();
  resetFlow();
}

// What cfg.volumeMl reports while no bottle size has been confirmed.
uint16_t calibratedVolumeMl() {
  long ml = lroundf((calFullG - calEmptyG) / FLUID_DENSITY_G_PER_ML);
  return (uint16_t)constrain(ml, (long)CFG_VOL_MIN, (long)CFG_VOL_MAX);
}

EmptyDetector emptyDetector;

void serviceLoadCell() {
  uint32_t now = millis();

  if (!scale.is_ready()) {
    if (now - lastReadyMs > HX_NOT_READY_LIMIT_MS) markHxOffline("no data (DT/SCK?)");
    return;
  }
  // DOUT is low, so read() returns right after the 25 clock pulses.
  int32_t raw = (int32_t)scale.read();
  lastReadyMs = now;

  if (raw == 0) {
    if (++zeroRun >= HX_ZERO_LIMIT) markHxOffline("raw=0 (VCC?)");
    return;
  }
  zeroRun = 0;

  bool connected;
  LOCK();
  connected = g.hxConnected;
  UNLOCK();
  if (!connected) {
    LOCK();
    g.hxConnected = true;
    UNLOCK();
    discardLeft = HX_DISCARD_AFTER_RECONNECT;
    Serial.println("HX711 online.");
  }
  if (discardLeft) {
    discardLeft--;
    return;
  }

  // Tare once, on the first good samples after power-on (hook empty).
  bool tared;
  LOCK();
  tared = g.tared;
  UNLOCK();
  if (!tared) {
    tareSum += raw;
    if (++tareCount >= HX_TARE_SAMPLES) {
      hxOffset = (int32_t)(tareSum / tareCount);
      LOCK();
      g.tared = true;
      UNLOCK();
      Serial.printf("Tare OK, offset=%ld\n", (long)hxOffset);
      resetFlow();
    }
    return;
  }

  medBuf[medPos] = raw;
  medPos = (medPos + 1) % HX_MEDIAN_N;
  if (medCount < HX_MEDIAN_N) medCount++;
  if (medCount < 3) return;

  float gross = (medianRaw() - hxOffset) / HX_COUNTS_PER_GRAM;
  // A calibrated empty bottle + tube must still count as hung.
  bool presentRaw = gross >= max(NO_BOTTLE_BELOW_G, 0.5f * calEmptyG);
  float fluidG = gross - calEmptyG;
  float fluidMl = max(0.0f, fluidG / FLUID_DENSITY_G_PER_ML);
  // A bottle size confirmed on the menu replaces the calibrated capacity; until
  // then capacity is exactly v3's.
  bool volumeSet;
  float volumeMl;
  LOCK();
  volumeSet = g.cfg.volumeSet;
  volumeMl = g.cfg.volumeMl;
  UNLOCK();
  float capacityMl = volumeSet ? volumeMl : max(1.0f, (calFullG - calEmptyG) / FLUID_DENSITY_G_PER_ML);
  float pct = constrain(fluidMl / capacityMl * 100.0f, 0.0f, 100.0f);
  // Lifting the bottle off leaves the tube on the hook, which weighs about what an empty bottle
  // does. The tracker sees the sharp drop and reports "no bottle" instead of "bag empty".
  float emptyBandG = calEmptyG + emptyLimitMl(capacityMl, EMPTY_AT_PCT, FLUID_DENSITY_G_PER_ML) * FLUID_DENSITY_G_PER_ML;
  bool present = bottleTrack.update(now, gross, presentRaw, emptyBandG);
  if (bottleTrack.justRemoved) Serial.printf("[BOTTLE] removed (weight %.1f g, band %.1f g)\n", gross, emptyBandG);
  if (bottleTrack.justDropped) Serial.printf("[BOTTLE] sudden drop of %.1f g, still hung: flow history reset\n", bottleTrack.dropG);
  if (bottleTrack.justHung) Serial.printf("[BOTTLE] hung again (weight %.1f g)\n", gross);
  if (bottleTrack.justDropped) resetFlow();

  // One flow point per second.
  float flow;
  LOCK();
  flow = g.flowMlPerHr;
  UNLOCK();
  if (now - lastFlowSampleMs >= 1000) {
    lastFlowSampleMs = now;
    if (!present || (!isnan(lastFlowGross) && gross - lastFlowGross > BOTTLE_SWAP_JUMP_G)) {
      resetFlow();  // bottle removed or replaced: old slope is meaningless
    }
    lastFlowGross = gross;
    if (present && (int32_t)(now - settleUntilMs) >= 0) flowEst.add(now, fluidG);
    flow = flowEst.flowCount >= FLOW_MIN_POINTS ? flowEst.adaptiveFlowMlPerHr(millis(), FLUID_DENSITY_G_PER_ML) : 0;
  }

  LOCK();
  g.grossG = max(0.0f, gross);
  g.bottlePresent = present;
  g.fluidMl = present ? fluidMl : 0;
  g.percent = present ? pct : 0;
  g.capacityMl = capacityMl;
  // Limitation: at the full -7 g, an empty 16 g bottle reads 9 g, under NO_BOTTLE_BELOW_G,
  // and shows HANG IV BOTTLE rather than the empty alarm. That threshold stays, since a
  // bare hook has drifted to 7.2 g and must not read as a hung bottle.
  if (!present) emptyDetector.reset();
  bool emptyHeld = present && emptyDetector.update(fluidMl <= emptyLimitMl(capacityMl, EMPTY_AT_PCT, FLUID_DENSITY_G_PER_ML));
  g.bottleEmpty = !present || emptyHeld;
  g.flowMlPerHr = flow;
  if (!g.cfg.volumeSet) g.cfg.volumeMl = calibratedVolumeMl();
  UNLOCK();
}

void setupLoadCell() {
  // doReset=false: reset() would call the blocking read() before we know the
  // chip is there. fastProcessor=false matches the tested timing.
  scale.begin(HX711_DT, HX711_SCK, false, false);
  lastReadyMs = millis();
  showBootStatus("HX711", "Taring - keep hook EMPTY", ST77XX_YELLOW);
  uint32_t t0 = millis();
  bool tared = false;
  while (millis() - t0 < 6000 && !tared) {
    serviceLoadCell();
    LOCK();
    tared = g.tared;
    UNLOCK();
    delay(5);
  }
  if (tared) {
    showBootStatus("HX711", "Tare OK - hang bottle", ST77XX_GREEN);
  } else {
    Serial.println("HX711 not ready at boot; will tare when it appears.");
    showBootStatus("HX711", "NOT DETECTED - retrying", ST77XX_RED);
  }
  delay(700);
}

// =====================================================================
// Pulse oximeter (Core 0 task)
// =====================================================================
uint32_t irRing[BUFFER_SIZE], redRing[BUFFER_SIZE];
uint32_t irLin[BUFFER_SIZE], redLin[BUFFER_SIZE];

void clearVitals() {
  LOCK();
  g.finger = false;
  g.hrValid = false;
  g.spo2Valid = false;
  g.signal = SIG_OFFLINE;
  UNLOCK();
}

bool maxStart() {
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) return false;
  particleSensor.setup(0x1F, 4, 3, 400, 411, 4096);
  return true;
}

void vitalsTask(void *) {
  bool connected = false;
  uint32_t lastRetry = 0, lastIdCheck = 0;
  uint32_t sampleIdx = 0, lastBeatIdx = 0;
  int hrHist[HR_KEEP];
  uint8_t hrCount = 0, hrPos = 0;
  uint32_t lastAcceptedMs = 0, lastSpo2Ms = 0, lastAlgoHrMs = 0;
  uint16_t ringPos = 0, ringCount = 0, sinceSpo2 = 0;
  bool haveBeat = false;
  uint8_t rejectRun = 0;
  int algoHr = 0, prevAlgoHr = 0;
  PulseDetector pulse;
  int lastSpo2 = 0, pendingSpo2 = 0;

  // Finger presence is debounced: a dip under the threshold shorter than
  // FINGER_OFF_SAMPLES is a slip (treated as motion), not a removal, so it
  // no longer wipes the heart-rate history.
  bool fingerOn = false;
  uint16_t onRun = 0, offRun = 0;
  uint32_t fingerSinceMs = 0;

  // Motion detector state.
  float dcFast = 0, dcSlow = 0;
  uint32_t prevIr = 0, motionUntilIdx = 0, lastMotionMs = 0;

  // SpO2 decimation (50 -> 25 sps).
  uint32_t pairIr = 0, pairRed = 0;
  uint8_t pairN = 0;

  // Last good values, held through motion and short dropouts.
  int heldHr = 0;
  uint32_t heldHrMs = 0;

  auto medianOf = [&](uint8_t n) {
    int tmp[HR_KEEP];
    for (uint8_t i = 0; i < n; i++) tmp[i] = hrHist[i];
    for (uint8_t i = 1; i < n; i++) {
      int v = tmp[i];
      int8_t j = i - 1;
      while (j >= 0 && tmp[j] > v) { tmp[j + 1] = tmp[j]; j--; }
      tmp[j + 1] = v;
    }
    return tmp[n / 2];
  };
  auto resetHr = [&]() {
    hrCount = hrPos = 0;
    haveBeat = false;
    rejectRun = 0;
  };
  auto resetSpo2Window = [&]() {
    ringCount = ringPos = sinceSpo2 = 0;
    pairN = 0;
    pairIr = pairRed = 0;
  };
  auto fingerRemoved = [&]() {
    fingerOn = false;
    brain.rr.clear();
    resetHr();
    resetSpo2Window();
    lastAlgoHrMs = lastSpo2Ms = heldHrMs = 0;
    prevAlgoHr = lastSpo2 = pendingSpo2 = 0;
  };

  bool wasOff = false;
  for (;;) {
    uint32_t now = millis();

    // Vitals switched off: sensor in low-power shutdown, nothing measured.
    bool on;
    LOCK();
    on = g.vitalsOn;
    UNLOCK();
    if (!on) {
      if (connected) {
        particleSensor.shutDown();
        connected = false;
        fingerRemoved();
        onRun = offRun = 0;
        Serial.println("MAX30102 switched off (vitals off).");
      }
      clearVitals();
      LOCK();
      g.maxConnected = false;
      UNLOCK();
      wasOff = true;
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (wasOff) {
      wasOff = false;
      particleSensor.wakeUp();  // maxStart() below resets and configures it again
      lastRetry = now - 2000;
    }

    if (!connected) {
      clearVitals();
      if (now - lastRetry >= 2000) {
        lastRetry = now;
        if (maxStart()) {
          connected = true;
          lastIdCheck = now;
          Serial.println("MAX30102 online.");
        }
      }
      LOCK();
      g.maxConnected = connected;
      UNLOCK();
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    // An unplugged sensor reads part ID 0 (I2C failure) instead of 0x15.
    if (now - lastIdCheck >= 1000) {
      lastIdCheck = now;
      if (particleSensor.readPartID() != MAX_PART_ID) {
        connected = false;
        fingerRemoved();
        onRun = offRun = 0;
        LOCK();
        g.maxConnected = false;
        UNLOCK();
        Serial.println("MAX30102 offline.");
        continue;
      }
    }

    particleSensor.check();
    while (particleSensor.available()) {
      uint32_t ir = particleSensor.getFIFOIR();
      uint32_t red = particleSensor.getFIFORed();
      particleSensor.nextSample();
      sampleIdx++;
      bool above = ir >= FINGER_THRESHOLD;
      if (above) {
        offRun = 0;
        if (onRun < 0xFFFF) onRun++;
      } else {
        onRun = 0;
        if (offRun < 0xFFFF) offRun++;
      }

      if (!fingerOn) {
        if (onRun < FINGER_ON_SAMPLES) continue;
        // Finger placed: seed the DC trackers and let it settle like motion.
        fingerOn = true;
        fingerSinceMs = millis();
        dcFast = dcSlow = ir;
        prevIr = ir;
        motionUntilIdx = sampleIdx + MOTION_HOLD_SAMPLES;
        lastMotionMs = millis();
        resetHr();
        resetSpo2Window();
        pulse.reset(ir);
      }
      if (offRun >= FINGER_OFF_SAMPLES) {
        fingerRemoved();
        continue;
      }

      // Motion: a sudden IR jump, the fast DC leaving the slow baseline, or a
      // brief slip under the finger threshold.
      bool motionNow = !above;
      if (above) {
        float jump = fabsf((float)ir - (float)prevIr);
        dcFast += ((float)ir - dcFast) / 8.0f;
        if (jump > MOTION_JUMP_FRAC * dcSlow || fabsf(dcFast - dcSlow) > MOTION_DRIFT_FRAC * dcSlow) {
          motionNow = true;
        }
        // The baseline follows faster while moving so it re-locks soon after.
        dcSlow += ((float)ir - dcSlow) / (motionNow ? 10.0f : 100.0f);
        prevIr = ir;
      }
      if (motionNow) {
        motionUntilIdx = sampleIdx + MOTION_HOLD_SAMPLES;
        lastMotionMs = millis();
      }

      // Fed every sample so the filters stay continuous (pulse_detector.h).
      bool movingNow = (int32_t)(motionUntilIdx - sampleIdx) > 0;
      bool beat = above && pulse.update(ir, sampleIdx, movingNow);
      if (beat) beatDetections++;
      if (rawStream) Serial.printf("R,%lu,%lu,%lu,%d,%d\n", (unsigned long)sampleIdx, (unsigned long)ir,
                                   (unsigned long)red, beat, movingNow);

      if ((int32_t)(motionUntilIdx - sampleIdx) > 0) {
        // While moving: no beat intervals (one spanning the motion is
        // meaningless) and no SpO2 window containing motion samples.
        haveBeat = false;
        brain.rr.restartClock();
        resetSpo2Window();
        continue;
      }

      // Heart rate: beat interval counted in samples. The detector sometimes
      // fires twice per heartbeat (measured: +7..15 bpm over the watch), so
      // once 3 beats are known, an early detection is treated as a second
      // bump inside the same beat and ignored.
      if (beat) {
        // Rhythm stream: keeps irregular beats (see vitals_ml.h).
        brain.rr.onDetection((uint32_t)lroundf(pulse.beatMs));
        if (!haveBeat) {
          haveBeat = true;  // first beat only starts the clock
          lastBeatIdx = sampleIdx;
        } else {
          uint32_t interval = sampleIdx - lastBeatIdx;
          float bpm = interval ? 60.0f * MAX_SPS / interval : 0;
          int med = hrCount >= 3 ? medianOf(hrCount) : 0;
          if (bpm > 200 || (med && bpm > med * 1.25f)) {
            // Too early: same heartbeat. Keep measuring from the previous beat.
            if (med && ++rejectRun >= 4) resetHr();
          } else if (bpm < 35 || (med && bpm < med * 0.75f)) {
            // Too late: a beat was missed. Restart the interval here.
            lastBeatIdx = sampleIdx;
            if (med && ++rejectRun >= 4) resetHr();
          } else {
            lastBeatIdx = sampleIdx;
            rejectRun = 0;
            hrHist[hrPos] = (int)(bpm + 0.5f);
            hrPos = (hrPos + 1) % HR_KEEP;
            if (hrCount < HR_KEEP) hrCount++;
            lastAcceptedMs = millis();
          }
        }
      }

      // SpO2: average sample pairs to 25 sps, rolling 4 s window, every second.
      pairIr += ir;
      pairRed += red;
      if (++pairN < SPO2_DECIMATE) continue;
      irRing[ringPos] = pairIr / SPO2_DECIMATE;
      redRing[ringPos] = pairRed / SPO2_DECIMATE;
      pairIr = pairRed = 0;
      pairN = 0;
      ringPos = (ringPos + 1) % BUFFER_SIZE;
      if (ringCount < BUFFER_SIZE) ringCount++;
      if (ringCount == BUFFER_SIZE && ++sinceSpo2 >= (uint16_t)(MAX_SPS / SPO2_DECIMATE)) {
        sinceSpo2 = 0;
        for (uint16_t i = 0; i < BUFFER_SIZE; i++) {
          uint16_t k = (ringPos + i) % BUFFER_SIZE;
          irLin[i] = irRing[k];
          redLin[i] = redRing[k];
        }
        int32_t spo2 = 0, aHr = 0;
        int8_t spo2Ok = 0, hrOk = 0;
        maxim_heart_rate_and_oxygen_saturation(irLin, BUFFER_SIZE, redLin, &spo2, &spo2Ok, &aHr, &hrOk);
        // SpO2 from our own ratio of ratios (see pulse_detector.h); Maxim's value
        // sat at 99-100% for any healthy reading.
        float spo2R = spo2Ratio(irLin, redLin, BUFFER_SIZE);
        spo2Ok = spo2R > 0.3f && spo2R < 1.6f;
        spo2 = spo2Ok ? (int32_t)constrain(lroundf(SPO2_A - SPO2_B * spo2R), 0L, 100L) : 0;
        // A one-off jump of more than 4 points (bench: 100 -> 71 right after
        // motion) is held back until the next window confirms it.
        if (spo2Ok == 1 && spo2 >= 70 && spo2 <= 100) {
          bool confirmed = !lastSpo2 || abs(spo2 - lastSpo2) <= 4 || abs(spo2 - pendingSpo2) <= 2;
          if (confirmed) {
            lastSpo2 = spo2;
            pendingSpo2 = 0;
            LOCK();
            g.spo2 = spo2;
            UNLOCK();
            lastSpo2Ms = millis();
          } else {
            pendingSpo2 = spo2;
          }
        }
        // The algorithm's own HR over the 4 s window is noisy (bench: 46..136
        // bpm while the beat detector read 64..73). It is only trusted when two
        // consecutive estimates agree within 12%, and only shown when there is
        // no held beat-detector value (see below).
        if (hrOk == 1 && aHr >= 40 && aHr <= 180) {
          if (prevAlgoHr && abs(aHr - prevAlgoHr) <= prevAlgoHr * 12 / 100) {
            algoHr = (aHr + prevAlgoHr) / 2;
            lastAlgoHrMs = millis();
          }
          prevAlgoHr = aHr;
        } else {
          prevAlgoHr = 0;
        }
      }
    }

    // Publish the vitals snapshot.
    now = millis();
    bool moving = fingerOn && (int32_t)(motionUntilIdx - sampleIdx) > 0;
    // Beat-detector HR is the measurement. While it recovers (after placing
    // the finger or after motion) the last good value is held; the SpO2
    // algorithm's estimate only fills in when nothing is held.
    int hr = 0;
    bool hrFresh = false;   // a beat-detector value: drives baseline and alarms
    bool hrEstimate = false;
    if (hrCount >= 3 && now - lastAcceptedMs < HR_STALE_MS) {
      hr = medianOf(hrCount);
      hrFresh = true;
    } else if (!(heldHrMs && now - heldHrMs < VITALS_HOLD_MS) && lastAlgoHrMs && now - lastAlgoHrMs < HR_STALE_MS) {
      hr = algoHr;
      hrEstimate = true;
    }
    if (hrFresh || hrEstimate) {
      heldHr = hr;
      heldHrMs = now;
    }
    // Hold the last good HR through motion and short dropouts instead of
    // blanking it on the dashboard.
    bool hrShown = fingerOn && heldHrMs && now - heldHrMs < VITALS_HOLD_MS;
    bool spo2Shown = fingerOn && lastSpo2Ms && now - lastSpo2Ms < VITALS_HOLD_MS;

    uint8_t signal = !fingerOn ? SIG_NO_FINGER : moving ? SIG_MOTION : (hrFresh || hrEstimate) ? SIG_OK : SIG_ACQUIRING;

    // Demo injection of a synthetic beat stream (serial "sim regular|irregular").
    uint8_t sim = simMode;
    static uint32_t simNextMs = 0;
    if ((sim == SIM_REGULAR || sim == SIM_IRREGULAR) && (int32_t)(now - simNextMs) >= 0) {
      uint16_t rr = sim == SIM_REGULAR ? (uint16_t)(800 + random(-15, 16)) : (uint16_t)random(450, 1150);
      brain.rr.push(rr);
      simNextMs = now + rr;
    }
    if (baselineResetRequested) {
      baselineResetRequested = false;
      brain.baseline.reset();
      Serial.println("Patient baseline reset; learning again.");
    }
    uint32_t lastBeatMs = max(lastAcceptedMs, brain.rr.lastKeptMs);
    VitalsInputs vin = {fingerOn, fingerSinceMs, lastMotionMs, lastBeatMs,
                        hrFresh, hr, spo2Shown && now - lastSpo2Ms < SPO2_FRESH_MS, 0};
    LOCK();
    vin.spo2 = g.spo2;
    UNLOCK();
    brain.evaluate(now, vin, sim == SIM_REGULAR || sim == SIM_IRREGULAR);
    brain.checkUnresponsive(now, vin, (SimMode)sim);

    LOCK();
    g.maxConnected = true;
    g.finger = fingerOn;
    g.hr = hrShown ? heldHr : 0;
    g.hrValid = hrShown;
    g.spo2Valid = spo2Shown;
    g.signal = signal;
    g.lastMotionMs = lastMotionMs;
    g.fingerSinceMs = fingerOn ? fingerSinceMs : 0;
    g.ml = brain.out;
    UNLOCK();

    // FIFO holds 32 samples (0.64 s at 50 sps); 20 ms between checks is plenty.
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// Rhythm model, patient baseline and unresponsive flag, as JSON fields.
int appendMlJson(char *out, size_t cap, const VitalsOutputs &m) {
  int n = snprintf(out, cap, ",\"rhythm\":\"%s\",\"baselinePct\":%u,\"hrOutOfRange\":%s,\"unresponsive\":%s",
                   rhythmName(m.rhythm), m.baselinePct, m.hrOutOfRange ? "true" : "false",
                   m.unresponsive ? "true" : "false");
  if (m.irregularProb >= 0) n += snprintf(out + n, cap - n, ",\"irregularProb\":%.2f", m.irregularProb);
  if (m.baselineLearned) n += snprintf(out + n, cap - n, ",\"hrLow\":%d,\"hrHigh\":%d", m.hrLow, m.hrHigh);
  if (m.unresponsive) n += snprintf(out + n, cap - n, ",\"unresponsiveWhy\":\"%s\"", m.unresponsiveWhy);
  return n;
}

// =====================================================================
// Firebase (own task, Core 1)
// =====================================================================
uint64_t epochMs() {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return (uint64_t)tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
}

// Appends to a JSON buffer and keeps len inside it: after a truncation every
// later append is a no-op, so nothing is ever written past the end.
void jsonAppend(char *body, size_t cap, int &len, const char *fmt, ...) {
  if (len < 0) len = 0;
  if ((size_t)len >= cap - 1) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(body + len, cap - len, fmt, ap);
  va_end(ap);
  if (n > 0) len += n;
  if ((size_t)len >= cap) len = cap - 1;
}

// An SSID can hold any byte: quotes and backslashes escaped, control bytes dropped.
void jsonEscape(char *out, size_t cap, const char *in) {
  size_t o = 0;
  for (; *in && o + 2 < cap; in++) {
    if ((uint8_t)*in < 0x20) continue;
    if (*in == '"' || *in == '\\') out[o++] = '\\';
    out[o++] = *in;
  }
  out[o] = 0;
}

// The live bed node, as pushed to Firebase and served on the hotspot.
int buildLiveJson(char *body, size_t cap) {
  State s;
  LOCK();
  s = g;
  UNLOCK();
  int len = 0;
  jsonAppend(body, cap, len,
    "{\"bed\":\"%s\",\"weightGrams\":%.1f,\"flowRateMlPerHr\":%.1f,\"bottlePercentRemaining\":%.1f,"
    "\"bottleEmpty\":%s,\"bottlePresent\":%s,\"lastUpdated\":%llu,\"sensorOnline\":%s,\"wifi\":%s,\"backlog\":%lu",
    BED_ID, constrain(s.grossG, 0.0f, 5000.0f), s.flowMlPerHr, s.percent,
    // bottleEmpty on the website means "ran dry": with no bottle hung it is false (g.bottleEmpty stays true internally).
    (s.bottlePresent && s.bottleEmpty) ? "true" : "false", s.bottlePresent ? "true" : "false",
    (unsigned long long)(s.timeSynced ? epochMs() : 0),
    (s.hxConnected && s.tared) ? "true" : "false", s.wifi ? "true" : "false",
    (unsigned long)logbook.backlog());
  // Always say why HR/SpO2 may be missing, so the dashboard need not guess.
  jsonAppend(body, cap, len, ",\"finger\":%s,\"signal\":\"%s\",\"vitalsOn\":%s",
             s.finger ? "true" : "false",
             !s.vitalsOn ? "off" : signalName(s.maxConnected ? s.signal : SIG_OFFLINE),
             s.vitalsOn ? "true" : "false");
  if (s.maxConnected && s.hrValid) jsonAppend(body, cap, len, ",\"heartRate\":%d", s.hr);
  if (s.maxConnected && s.spo2Valid) jsonAppend(body, cap, len, ",\"spo2\":%d", s.spo2);
  jsonAppend(body, cap, len, ",\"fluidMl\":%.1f,\"capacityMl\":%.1f", s.fluidMl, s.capacityMl);
  if (s.maxConnected && (size_t)len < cap - 1) {
    len += appendMlJson(body + len, cap - len, s.ml);
    if ((size_t)len >= cap) len = cap - 1;
  }
  // Added in v4, additive only. RTDB stores nothing for an empty array or a null,
  // so readers see "alarms" and "ip" as missing in those cases.
  jsonAppend(body, cap, len,
             ",\"cfg\":{\"rxMlHr\":%u,\"devPct\":%u,\"lowPct\":%u,\"volumeMl\":%u},\"alarms\":[",
             s.cfg.rxMlHr, s.cfg.devPct, s.cfg.lowPct, s.cfg.volumeMl);
  for (uint8_t i = 0; i < s.alarms.count; i++) {
    jsonAppend(body, cap, len, "%s\"%s\"", i ? "," : "", alarmKindName(s.alarms.kinds[i]));
  }
  jsonAppend(body, cap, len, s.ip[0] ? "],\"ip\":\"%s\"" : "],\"ip\":null", s.ip);
  // Phase 4: the device's truth for the website (docs/CONTRACT.md).
  jsonAppend(body, cap, len,
             ",\"infusion\":{\"state\":\"%s\",\"elapsedSec\":%lu,\"startedAt\":%llu,\"doseVolumeMl\":%u,"
             "\"dosesTotal\":%u,\"dosesDone\":%u,\"rev\":%lu,\"updatedAt\":%llu,\"updatedBy\":\"%s\"}",
             infStateName(s.infSnap.state), (unsigned long)s.infSnap.elapsedSec,
             (unsigned long long)s.infSnap.startedAt, s.infSnap.doseVolumeMl, s.infSnap.dosesTotal,
             s.infSnap.dosesDone, (unsigned long)s.infSnap.rev, (unsigned long long)s.infSnap.updatedAt,
             s.infSnap.byWeb ? "web" : "device");
  if (s.wifi && s.wifiSsid[0]) {
    char ssid[70];
    jsonEscape(ssid, sizeof(ssid), s.wifiSsid);
    jsonAppend(body, cap, len, ",\"wifiSsid\":\"%s\",\"rssi\":%d", ssid, constrain(s.rssi, -127, 0));
  }
  if (s.testAckN) jsonAppend(body, cap, len, ",\"testAck\":{\"n\":%lu,\"r\":\"%s\"}", (unsigned long)s.testAckN, s.testAckR);
  jsonAppend(body, cap, len, "}");
  if ((size_t)len >= cap - 1) {
    static bool warned = false;
    if (!warned) Serial.println("Live JSON truncated: raise LIVE_JSON_CAP.");
    warned = true;
  }
  return len;
}

// One record per second for the offline logbook (called from loop).
void logSecond() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  State s;
  LOCK();
  s = g;
  UNLOCK();
  LogRec r = {};
  r.upMs = millis();
  r.boot = logbook.boot;
  r.flowX10 = (uint16_t)constrain(s.flowMlPerHr * 10.0f, 0.0f, 65000.0f);
  r.weightX10 = (uint16_t)constrain(s.grossG * 10.0f, 0.0f, 65000.0f);
  r.pct = (uint8_t)constrain(lroundf(s.percent), 0L, 100L);
  r.hr = s.maxConnected && s.hrValid ? (uint8_t)constrain(s.hr, 0, 255) : 0;
  r.spo2 = s.maxConnected && s.spo2Valid ? (uint8_t)s.spo2 : 0;
  r.prob = s.maxConnected && s.ml.irregularProb >= 0 ? (uint8_t)lroundf(s.ml.irregularProb * 200.0f) : 255;
  r.flags = (s.bottleEmpty ? LF_EMPTY : 0) | ((s.hxConnected && s.tared) ? LF_ONLINE : 0) |
            (s.finger ? LF_FINGER : 0) | (s.signal == SIG_MOTION ? LF_MOTION : 0) |
            (s.ml.rhythm == RHYTHM_IRREGULAR ? LF_IRREGULAR : 0) | (s.ml.unresponsive ? LF_UNRESP : 0) |
            (s.ml.hrOutOfRange ? LF_OUT_OF_RANGE : 0);
  logbook.append(r);
}

// ---- Wi-Fi connection manager (netTask; boot scan from setup)
// Copies finished scan results into wifiList. n = WiFi.scanComplete() result.
void wifiPublishScan(int n) {
  static WifiEntry raw[40];  // only netTask and setup (before netTask starts) call this
  uint8_t nRaw = 0;
  for (int i = 0; i < n && nRaw < 40; i++) {
    WifiEntry &e = raw[nRaw++];
    strlcpy(e.ssid, WiFi.SSID(i).c_str(), sizeof(e.ssid));
    e.rssi = (int16_t)WiFi.RSSI(i);
    e.secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    e.saved = -1;
  }
  WiFi.scanDelete();
  WifiEntry list[WIFI_LIST_MAX];
  uint8_t nList = wifiBuildList(raw, nRaw, WIFI_NETS, WIFI_NETS_COUNT, list);
  LOCK();
  memcpy(wifiList, list, sizeof(list));
  wifiListN = nList;
  wifiScanState = n >= 0 ? WS_DONE : WS_FAILED;
  wifiListSeq++;
  UNLOCK();
  Serial.printf("WiFi scan: %d networks, %u listed\n", n, nList);
}

void wifiJoin(const WifiEntry &e, const char *why) {
  const char *pass = e.saved >= 0 ? WIFI_NETS[e.saved].password : "";
  Serial.printf("WiFi: joining %s (%s)\n", e.ssid, why);
  WiFi.disconnect(false, false);
  WiFi.begin(e.ssid, pass);
}

// No saved network seen (it may be hidden): try the preferred saved one blindly,
// as v4 always did with its single network.
void wifiJoinBlind(const char *prefer) {
  int8_t i = wifiSavedIndex(prefer, WIFI_NETS, WIFI_NETS_COUNT);
  if (i < 0) i = 0;
  Serial.printf("WiFi: no saved network in range, trying %s anyway\n", WIFI_NETS[i].ssid);
  WiFi.disconnect(false, false);
  WiFi.begin(WIFI_NETS[i].ssid, WIFI_NETS[i].password);
}

// After a scan: the network to join on its own. Manual pick, else last good.
int wifiAutoPick(const char *manual) {
  char prefer[33];
  LOCK();
  strlcpy(prefer, manual[0] ? manual : wifiLastGood, sizeof(prefer));
  int pick = wifiPickAuto(wifiList, wifiListN, prefer);
  WifiEntry e = pick >= 0 ? wifiList[pick] : WifiEntry{};
  UNLOCK();
  if (pick >= 0) wifiJoin(e, manual[0] ? "manual pick" : "auto");
  else wifiJoinBlind(prefer);
  return pick;
}

// Called every netTask pass. Disconnected: an async scan every 30 s, then the
// strongest saved network (or the manual pick, which holds until reboot).
void serviceWifiManager(uint32_t now, bool wifi) {
  static bool scanning = false, autoScan = false;
  static uint32_t lastAutoScan = millis();  // setup() just scanned and tried to join
  static char manual[33] = "";

  bool scanReq, joinReq;
  WifiEntry join;
  LOCK();
  scanReq = wifiScanRequest;
  joinReq = wifiJoinRequest;
  join = wifiJoinEntry;
  wifiScanRequest = wifiJoinRequest = false;
  UNLOCK();

  if (joinReq) {
    strlcpy(manual, join.ssid, sizeof(manual));
    wifiJoin(join, "manual pick");
    lastAutoScan = now;  // give it 30 s before an auto scan disturbs it
  }
  if (!scanning && (scanReq || (!wifi && now - lastAutoScan >= 30000))) {
    autoScan = !scanReq;
    lastAutoScan = now;
    // A connect attempt in progress makes an auto scan fail; a scan the nurse
    // asked for leaves it alone.
    if (autoScan) WiFi.disconnect(false, false);
    int r = WiFi.scanNetworks(true);
    scanning = r == WIFI_SCAN_RUNNING;
    LOCK();
    wifiScanState = scanning ? WS_SCANNING : WS_FAILED;
    UNLOCK();
    if (!scanning && autoScan) wifiAutoPick(manual);
  }
  if (scanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    scanning = false;
    if (n >= 0) {
      wifiPublishScan(n);
    } else {
      LOCK();
      wifiScanState = WS_FAILED;
      UNLOCK();
      Serial.println("WiFi scan failed.");
    }
    if (autoScan && WiFi.status() != WL_CONNECTED) wifiAutoPick(manual);
  }
}

void netTask(void *) {
  WiFiClientSecure client;
  client.setInsecure();  // no certificate pinning (hackathon build)
  HTTPClient https;
  https.setReuse(true);
  https.setTimeout(3000);  // a stalled request must not freeze the live view
  String url = String(DATABASE_URL) + "/beds/" + BED_ID + ".json?auth=" + DATABASE_SECRET;
  String histUrl = String(DATABASE_URL) + "/history/" + BED_ID + ".json?auth=" + DATABASE_SECRET;
  String ctlUrl = String(DATABASE_URL) + "/control/" + BED_ID + ".json?auth=" + DATABASE_SECRET;
  String evtUrl = String(DATABASE_URL) + "/events/" + BED_ID + ".json?auth=" + DATABASE_SECRET;
  uint32_t lastEvtFail = 0;
  int lastLoggedEvt = 0;
  uint32_t lastPoll = 0;
  int lastLoggedPoll = 0;

  uint32_t lastPush = 0, lastBatchFail = 0, liveFirstUntil = 0;
  float lastPushedGross = -1000;
  bool lastPushedPresent = false;
  int lastLoggedCode = 0, lastLoggedBatch = 0;
  bool anchored = false;
  char ip[16] = "";
  char ssid[33] = "";
  int rssi = 0;
  uint32_t lastIpMs = 0;

  for (;;) {
    uint32_t now = millis();
    bool wifi = WiFi.status() == WL_CONNECTED;
    bool synced = time(nullptr) > 1700000000;
    if (!wifi) {
      ip[0] = 0;
      ssid[0] = 0;
      rssi = 0;
    } else if (!ip[0] || now - lastIpMs >= 1000) {
      lastIpMs = now;
      strlcpy(ip, WiFi.localIP().toString().c_str(), sizeof(ip));
      strlcpy(ssid, WiFi.SSID().c_str(), sizeof(ssid));
      rssi = WiFi.RSSI();
    }
    LOCK();
    g.wifi = wifi;
    g.timeSynced = synced;
    memcpy(g.ip, ip, sizeof(ip));
    memcpy(g.wifiSsid, ssid, sizeof(ssid));
    g.rssi = rssi;
    UNLOCK();
    serviceWifiManager(now, wifi);
    // First NTP sync of this boot: every record logged so far gets exact time.
    if (synced && !anchored) {
      logbook.anchor((int64_t)epochMs());
      anchored = true;
    }

    if (!wifi) {
      // serviceWifiManager() rescans every 30 s; each scan briefly disturbs the hotspot.
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (!synced) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    // A bottle hung, lifted or swapped goes up at once, ahead of history backfill.
    float grossNow;
    bool presentNow;
    LOCK();
    grossNow = g.grossG;
    presentNow = g.bottlePresent;
    UNLOCK();
    bool bigChange = fabsf(grossNow - lastPushedGross) > 3.0f || presentNow != lastPushedPresent;
    if (bigChange) liveFirstUntil = now + 3000;
    if (bigChange || now - lastPush >= PUSH_INTERVAL_MS) {
      lastPush = now;
      lastPushedGross = grossNow;
      lastPushedPresent = presentNow;
      char body[LIVE_JSON_CAP];
      int len = buildLiveJson(body, sizeof(body));
      int code = -1;
      if (https.begin(client, url)) {
        https.addHeader("Content-Type", "application/json");
        code = https.PUT((uint8_t *)body, len);
        https.end();
      }
      LOCK();
      g.lastHttp = code;
      if (code == 200) g.cloudOkMs = millis();
      UNLOCK();
      if (code != lastLoggedCode) {
        lastLoggedCode = code;
        if (code > 0) Serial.printf("Firebase PUT -> HTTP %d\n", code);
        else Serial.printf("Firebase PUT failed: %s\n", https.errorToString(code).c_str());
        if (code == 401) Serial.println("401: DATABASE_SECRET is wrong or missing.");
      }
    }

    // Unusual flow events kept on flash: a few at a time, keyed by start time.
    if ((int32_t)(now - liveFirstUntil) >= 0 && now - lastEvtFail > 5000 && eventsLog.backlog()) {
      String batch;
      uint32_t endSeq = eventsLog.nextBatch(batch, logbook, 8);
      if (endSeq) {
        int code = -1;
        if (https.begin(client, evtUrl)) {
          https.addHeader("Content-Type", "application/json");
          code = https.sendRequest("PATCH", (uint8_t *)batch.c_str(), batch.length());
          https.end();
        }
        if (code == 200) eventsLog.commit(endSeq);
        else lastEvtFail = now;
        if (code != lastLoggedEvt) {
          lastLoggedEvt = code;
          Serial.printf("Events PATCH -> %d, %lu still waiting\n", code, (unsigned long)eventsLog.backlog());
        }
      }
    }

    // Website changes: one small GET of control/<bed> every 4 s. Parsed here,
    // applied by loop() (which owns the menu, the course and NVS).
    if (now - lastPoll >= CONTROL_POLL_MS) {
      lastPoll = now;
      int code = -1;
      String reply;
      if (https.begin(client, ctlUrl)) {
        code = https.GET();
        if (code == 200 && https.getSize() <= 4096) reply = https.getString();
        https.end();
      }
      ControlSnapshot snap;
      bool parsed = code == 200 && parseControl(reply.c_str(), reply.length(), snap);
      LOCK();
      ctlLastCode = code;
      ctlLastMs = millis();
      if (parsed) {
        ctlInbox = snap;
        ctlLast = snap;
        ctlFresh = true;
      }
      UNLOCK();
      if (code != lastLoggedPoll || (code == 200 && !parsed)) {
        lastLoggedPoll = code;
        if (code == 200 && !parsed) Serial.println("control GET: reply is not JSON, ignored");
        else Serial.printf("control GET -> %d\n", code);
      }
    }

    // Backfill: between live pushes, upload logged seconds to history/<bed>.
    // Keys are epoch ms, so a re-sent batch overwrites itself.
    if ((int32_t)(now - liveFirstUntil) >= 0 && now - lastBatchFail > 5000) {
      String batch;
      uint32_t endSeq = logbook.nextBatch(batch, 60);
      if (endSeq) {
        int code = -1;
        if (https.begin(client, histUrl)) {
          https.addHeader("Content-Type", "application/json");
          code = https.sendRequest("PATCH", (uint8_t *)batch.c_str(), batch.length());
          https.end();
        }
        if (code == 200) logbook.commit(endSeq);
        else lastBatchFail = now;
        if (code != lastLoggedBatch) {
          lastLoggedBatch = code;
          Serial.printf("History PATCH -> %d, %lu still waiting\n", code, (unsigned long)logbook.backlog());
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// =====================================================================
// TFT (Core 1, from loop)
// =====================================================================
#define ROW_FLUID_Y 26
#define ROW_FLOW_Y  40
#define ROW_HR_Y    54
#define ROW_SPO2_Y  68
#define BANNER_Y    92
#define BANNER_H    34
#define VALUE_X     52
#define FOOTER_Y    78   // one text line between the SpO2 row and the banner rule
#define COLOR_GREY  0x8410

String shown[4];
String shownBanner;
String shownFooter;
uint16_t shownBannerColor = 0;
MenuEngine menu;

void showBootStatus(const char *title, const String &subtitle, uint16_t color) {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(8, 20);
  tft.print(title);
  tft.setTextSize(1);
  tft.setTextColor(color);
  tft.setCursor(8, 50);
  tft.print(subtitle);
}

void setupDisplayLayout() {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(4, 2);
  tft.print("VitalFlow");
  if (cfgWarning) {
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_ORANGE);
    tft.setCursor(130, 6);
    tft.print("NVS!");
  }
  tft.drawFastHLine(0, 20, 160, ST77XX_WHITE);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, ROW_FLUID_Y); tft.print("Fluid:");
  tft.setCursor(4, ROW_FLOW_Y);  tft.print("Flow:");
  tft.setCursor(4, ROW_HR_Y);    tft.print("HR:");
  tft.setCursor(4, ROW_SPO2_Y);  tft.print("SpO2:");
  tft.drawFastHLine(0, BANNER_Y - 6, 160, ST77XX_WHITE);
  for (auto &s : shown) s = "";
  shownBanner = "";
  shownFooter = "";
}

void drawFooter(const String &text) {
  if (menu.isOpen() || shownFooter == text) return;
  shownFooter = text;
  tft.fillRect(0, FOOTER_Y, 160, 8, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_GREY);
  tft.setCursor(4, FOOTER_Y);
  tft.print(text);
}

void drawRow(uint8_t i, int y, const String &text, uint16_t color) {
  if (menu.isOpen()) return;  // the menu owns the area above the banner
  String key = text + "|" + String(color);
  if (shown[i] == key) return;  // redraw only on change: no flicker
  shown[i] = key;
  tft.fillRect(VALUE_X, y, 160 - VALUE_X, 10, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(color);
  tft.setCursor(VALUE_X, y);
  tft.print(text);
}

void drawBanner(const String &text, uint16_t color) {
  ledFromBanner(text, color);
  voiceFromBanner(text);
  if (text == shownBanner && color == shownBannerColor) return;
  shownBanner = text;
  shownBannerColor = color;
  tft.fillRect(0, BANNER_Y, 160, BANNER_H, color);
  tft.setTextColor(ST77XX_BLACK);
  tft.setTextSize(1);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
  tft.setCursor((160 - w) / 2, BANNER_Y + (BANNER_H - h) / 2);
  tft.print(text);
}

bool emptyAlarmActive = false, vitalsAlarmActive = false;
bool rhythmAlarmActive = false;
uint32_t lastUnrespBeepMs = 0;
uint32_t lastEmptyBeepMs = 0;

void updateDisplayAndAlarms() {
  static uint32_t last = 0;
  if (millis() - last < 150) return;
  last = millis();

  State s;
  LOCK();
  s = g;
  UNLOCK();

  bool hxOk = s.hxConnected && s.tared;

  // Fluid + flow rows
  if (!s.hxConnected) {
    drawRow(0, ROW_FLUID_Y, "Not connected", ST77XX_RED);
    drawRow(1, ROW_FLOW_Y, "--", ST77XX_RED);
  } else if (!s.tared) {
    drawRow(0, ROW_FLUID_Y, "Taring...", ST77XX_YELLOW);
    drawRow(1, ROW_FLOW_Y, "--", ST77XX_YELLOW);
  } else if (!s.bottlePresent) {
    drawRow(0, ROW_FLUID_Y, "No bottle", ST77XX_YELLOW);
    drawRow(1, ROW_FLOW_Y, "--", ST77XX_YELLOW);
  } else {
    char buf[24];
    snprintf(buf, sizeof(buf), "%.0f mL (%.0f%%)", s.fluidMl, s.percent);
    drawRow(0, ROW_FLUID_Y, buf, s.bottleEmpty ? ST77XX_RED : (s.percent < s.cfg.lowPct ? ST77XX_ORANGE : ST77XX_WHITE));
    snprintf(buf, sizeof(buf), "%.2f mL/min", s.flowMlPerHr / 60.0f);
    drawRow(1, ROW_FLOW_Y, buf, ST77XX_WHITE);
  }

  // Vitals rows
  bool hrBad = s.hrValid && (s.hr < HR_LOW || s.hr > HR_HIGH);
  bool spo2Bad = s.spo2Valid && s.spo2 < SPO2_LOW;
  if (!s.vitalsOn) {
    drawRow(2, ROW_HR_Y, "off", COLOR_GREY);
    drawRow(3, ROW_SPO2_Y, "off", COLOR_GREY);
  } else if (!s.maxConnected) {
    drawRow(2, ROW_HR_Y, "Not connected", ST77XX_RED);
    drawRow(3, ROW_SPO2_Y, "Not connected", ST77XX_RED);
  } else if (!s.finger) {
    drawRow(2, ROW_HR_Y, "Place finger", ST77XX_YELLOW);
    drawRow(3, ROW_SPO2_Y, "Place finger", ST77XX_YELLOW);
  } else {
    // While the finger moves, held values are shown in yellow.
    bool moving = s.signal == SIG_MOTION;
    const char *waiting = moving ? "Hold still" : "reading...";
    drawRow(2, ROW_HR_Y, s.hrValid ? String(s.hr) + " bpm" : String(waiting),
            s.hrValid ? (hrBad ? ST77XX_RED : moving ? ST77XX_YELLOW : ST77XX_GREEN) : ST77XX_YELLOW);
    drawRow(3, ROW_SPO2_Y, s.spo2Valid ? String(s.spo2) + " %" : String(waiting),
            s.spo2Valid ? (spo2Bad ? ST77XX_RED : moving ? ST77XX_YELLOW : ST77XX_GREEN) : ST77XX_YELLOW);
  }

  // Alarms: empty bottle repeats while it lasts; vitals beeps once per episode.
  bool emptyNow = hxOk && s.bottlePresent && s.bottleEmpty;
  if (emptyNow && (!emptyAlarmActive || millis() - lastEmptyBeepMs > EMPTY_ALARM_REPEAT_MS)) {
    lastEmptyBeepMs = millis();
    playAlertEmptyBottle();
  }
  emptyAlarmActive = emptyNow;

  // High HR held 10 s = "patient stressed": orange banner, one short beep.
  // Low HR held 5 s = critical: red banner, alarm every 5 s while it lasts.
  // Low SpO2 stays the red VITALS ALERT.
  static uint32_t hrHighSince = 0, hrLowSince = 0, lastLowBeepMs = 0;
  static bool stressedActive = false;
  uint32_t nowMs = millis();
  bool hrValidNow = s.maxConnected && s.finger && s.hrValid;
  hrHighSince = hrValidNow && s.hr > HR_HIGH ? (hrHighSince ? hrHighSince : nowMs) : 0;
  hrLowSince = hrValidNow && s.hr < HR_LOW ? (hrLowSince ? hrLowSince : nowMs) : 0;
  bool stressed = hrHighSince && nowMs - hrHighSince >= 10000;
  bool hrLowNow = hrLowSince && nowMs - hrLowSince >= 5000;
  if (stressed && !stressedActive && !emptyNow) playAlertShort(SAY_HR_HIGH);
  stressedActive = stressed;
  if (hrLowNow && nowMs - lastLowBeepMs > 5000) {
    lastLowBeepMs = nowMs;
    playAlertVitals(SAY_HR_LOW);
  }

  bool vitalsNow = spo2Bad;
  if (vitalsNow && !vitalsAlarmActive && !emptyNow) playAlertVitals(SAY_SPO2_LOW);
  vitalsAlarmActive = vitalsNow;

  // Possible unresponsive patient: repeats every 5 s while it lasts.
  bool unresp = s.maxConnected && s.ml.unresponsive;
  if (unresp && millis() - lastUnrespBeepMs > 5000) {
    lastUnrespBeepMs = millis();
    playAlertVitals(SAY_UNRESPONSIVE);
  }
  // Irregular rhythm / HR outside this patient's range: once per episode.
  bool rhythmNow = s.maxConnected && (s.ml.rhythm == RHYTHM_IRREGULAR || s.ml.hrOutOfRange);
  if (rhythmNow && !rhythmAlarmActive && !emptyNow && !vitalsNow && !hrLowNow && !stressed) playAlertVitals(SAY_IRREGULAR);
  rhythmAlarmActive = rhythmNow;

  // Flow off the order (only with an order set): handled like "patient stressed",
  // held 10 s, then one short beep per episode. See FIRMWARE_QUESTIONS.md Q5.
  static uint32_t flowOffSince = 0;
  static bool flowOffActive = false;
  bool flowHigh = s.alarms.has(ALARM_FLOW_HIGH);
  bool flowOffNow = flowHigh || s.alarms.has(ALARM_FLOW_LOW);
  flowOffSince = flowOffNow ? (flowOffSince ? flowOffSince : nowMs) : 0;
  bool flowOffHeld = flowOffSince && nowMs - flowOffSince >= 10000;
  if (flowOffHeld && !flowOffActive && !emptyNow) playAlertShort(flowHigh ? SAY_FLOW_FAST : SAY_FLOW_SLOW);
  flowOffActive = flowOffHeld;

  // Spoken only (these two never beeped): flow stopped and fluid low, once per episode.
  static bool flowStoppedActive = false, lowVolumeActive = false;
  bool flowStoppedNow = s.alarms.has(ALARM_FLOW_STOPPED);
  if (flowStoppedNow && !flowStoppedActive && !emptyNow) sayAlert(SAY_FLOW_STOPPED);
  flowStoppedActive = flowStoppedNow;
  bool lowVolumeNow = s.alarms.has(ALARM_LOW_VOLUME);
  if (lowVolumeNow && !lowVolumeActive && !emptyNow) sayAlert(SAY_FLUID_LOW);
  lowVolumeActive = lowVolumeNow;

  // Infusion timer and doses; the IP is on Show IP and the NO WIFI banner.
  char footer[32];
  infFooterText(inf, millis(), footer, sizeof(footer));
  if (inf.needsStart && millis() / 2000 % 2) strlcpy(footer, "Paused - Press Start", sizeof(footer));
  drawFooter(footer);

  // Banner: most important first. It stays live while the menu is open.
  if (unresp) drawBanner("CHECK PATIENT NOW", ST77XX_RED);
  else if (!s.hxConnected) drawBanner("LOAD CELL OFFLINE", ST77XX_RED);
  else if (!s.tared) drawBanner("TARING - HOOK EMPTY", ST77XX_YELLOW);
  else if (!s.bottlePresent) drawBanner("HANG IV BOTTLE", ST77XX_YELLOW);
  else if (s.bottleEmpty) drawBanner("BOTTLE EMPTY", ST77XX_RED);
  else if (hrLowNow) drawBanner("LOW HEART RATE", ST77XX_RED);
  else if (vitalsNow) drawBanner("VITALS ALERT", ST77XX_RED);
  else if (s.alarms.has(ALARM_FLOW_STOPPED)) drawBanner("FLOW STOPPED", ST77XX_RED);
  else if (stressed) drawBanner("PATIENT STRESSED", ST77XX_ORANGE);
  else if (s.maxConnected && s.ml.rhythm == RHYTHM_IRREGULAR) drawBanner("IRREGULAR HEARTBEAT", ST77XX_ORANGE);
  else if (s.maxConnected && s.ml.hrOutOfRange) drawBanner("HR OUTSIDE PATIENT RANGE", ST77XX_ORANGE);
  else if (bannerEventType >= 0 && millis() - bannerEventMs < 60000)
    drawBanner(String("Unusual flow: ") + flowEventName(bannerEventType), ST77XX_ORANGE);
  else if (flowOffHeld) drawBanner(flowHigh ? "FLOW ABOVE ORDER" : "FLOW BELOW ORDER", ST77XX_ORANGE);
  else if (s.percent < s.cfg.lowPct) drawBanner("LOW VOLUME", ST77XX_ORANGE);
  else if (!s.maxConnected && s.vitalsOn) drawBanner("PULSE-OX OFFLINE", ST77XX_ORANGE);
  else if (!s.wifi) drawBanner("NO WIFI - AP 192.168.4.1", ST77XX_ORANGE);
  else drawBanner("STATUS: OK", ST77XX_GREEN);
}

// =====================================================================
// Alarm engine (rules.h): needs no network, runs while the menu is open
// =====================================================================
void serviceAlarmEngine() {
  static uint32_t last = 0;
  static uint32_t flowingAtMs = millis();
  uint32_t now = millis();
  if (now - last < 250) return;
  last = now;

  State s;
  LOCK();
  s = g;
  UNLOCK();
  flowingAtMs = noteFlowing(flowingAtMs, s.flowMlPerHr, s.bottleEmpty, now);

  // Same conditions as the JSON the dashboard reads in buildLiveJson().
  Reading r = {};
  r.bottlePercentRemaining = s.percent;
  r.bottleEmpty = s.bottleEmpty;
  r.bottlePresent = s.bottlePresent;
  r.flowRateMlPerHr = s.flowMlPerHr;
  r.hasHeartRate = s.maxConnected && s.hrValid;
  r.heartRate = s.hr;
  r.rhythmIrregular = s.maxConnected && s.ml.rhythm == RHYTHM_IRREGULAR;
  r.hrOutOfRange = s.maxConnected && s.ml.hrOutOfRange;
  r.hasHrLow = s.maxConnected && s.ml.baselineLearned;
  r.unresponsive = s.maxConnected && s.ml.unresponsive;
  r.flowingAtMs = flowingAtMs;
  AlarmSet alarms = evaluate(r, s.cfg, now);

  LOCK();
  g.alarms = alarms;
  UNLOCK();
}

// =====================================================================
// Settings menu (menu.h): the top of the screen; the alarm banner stays below it
// =====================================================================
#define MENU_ROW_Y 12
#define MENU_ROW_H 9
#define MENU_AREA_H 85

const char *const MENU_LABELS[ITEM_COUNT] = {"Rate mL/hr", "Tolerance", "Low volume", "Bottle",
                                             "Infusion", "Wi-Fi", "Vitals", "BP estimate (exp)",
                                             "Events", "Show IP", "Speaker test", "LED test",
                                             "Factory defaults", "Exit"};
const char *const INF_ROW_LABELS[INF_ROW_COUNT] = {"", "Dose done +1", "Dose volume", "Doses done",
                                                   "Doses total", "Reset course", "Back"};

void menuValueText(uint8_t item, uint16_t value, char *out, size_t cap) {
  switch (item) {
    case ITEM_RATE:
      if (value) snprintf(out, cap, "%u", value);
      else strlcpy(out, "no order", cap);
      break;
    case ITEM_TOLERANCE: snprintf(out, cap, "+/-%u%%", value); break;
    case ITEM_LOW_VOLUME: snprintf(out, cap, "%u%%", value); break;
    case ITEM_BOTTLE: snprintf(out, cap, "%u mL", value); break;
    default: out[0] = 0; break;
  }
}

void drawMenuRow(uint8_t item, const Config &live) {
  if (item < menu.top || item >= menu.top + MENU_VISIBLE_ROWS) return;
  bool selected = item == menu.selected;
  bool editing = selected && menu.screen == MENU_EDIT;
  int y = MENU_ROW_Y + (item - menu.top) * MENU_ROW_H;
  uint16_t bg = editing ? ST77XX_YELLOW : selected ? ST77XX_CYAN : ST77XX_BLACK;
  tft.fillRect(0, y, 160, MENU_ROW_H, bg);
  tft.setTextSize(1);
  tft.setTextColor(selected ? ST77XX_BLACK : ST77XX_WHITE);
  tft.setCursor(2, y + 1);
  tft.print(MENU_LABELS[item]);

  ConfigField field;
  if (menuItemField(item, field)) {
    char value[12];
    menuValueText(item, editing ? menu.editValue : configGet(live, field), value, sizeof(value));
    tft.setCursor(158 - 6 * strlen(value), y + 1);
    tft.print(value);
  } else if (item == ITEM_VITALS) {
    LOCK();
    bool on = g.vitalsOn;
    UNLOCK();
    tft.setCursor(158 - 6 * (on ? 2 : 3), y + 1);
    tft.print(on ? "on" : "off");
  } else if (item == ITEM_INFUSION) {
    const char *state = infStateName(inf.state);
    tft.setCursor(158 - 6 * strlen(state), y + 1);
    tft.print(state);
  }
}

// ---- Infusion screen: a status line, then INF_ROW_COUNT rows
const char *infRunLabel() {
  switch (inf.state) {
    case INF_RUNNING: return "Pause";
    case INF_PAUSED: return "Resume";
    case INF_DONE: return "Course done";
    default: return "Start";
  }
}

// State and elapsed time; redraws only when the text changed, unless forced.
void drawInfStatus(bool force) {
  static char shownStatus[32];
  char text[32];
  uint32_t sec = inf.elapsedSec(millis());
  snprintf(text, sizeof(text), "%-12s %02lu:%02lu:%02lu", inf.needsStart ? "Press Start" : infStateName(inf.state),
           (unsigned long)(sec / 3600), (unsigned long)(sec / 60 % 60), (unsigned long)(sec % 60));
  if (!force && strcmp(text, shownStatus) == 0) return;
  strlcpy(shownStatus, text, sizeof(shownStatus));
  tft.fillRect(0, MENU_ROW_Y, 160, MENU_ROW_H, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(inf.state == INF_RUNNING ? ST77XX_GREEN : ST77XX_YELLOW);
  tft.setCursor(2, MENU_ROW_Y + 1);
  tft.print(text);
}

void drawInfRow(uint8_t row) {
  bool selected = row == menu.infRow;
  bool editing = selected && menu.screen == MENU_INF_EDIT;
  int y = MENU_ROW_Y + (row + 1) * MENU_ROW_H;
  uint16_t bg = editing ? ST77XX_YELLOW : selected ? ST77XX_CYAN : ST77XX_BLACK;
  tft.fillRect(0, y, 160, MENU_ROW_H, bg);
  tft.setTextSize(1);
  tft.setTextColor(selected ? ST77XX_BLACK : ST77XX_WHITE);
  tft.setCursor(2, y + 1);
  tft.print(row == INF_ROW_RUN ? infRunLabel() : INF_ROW_LABELS[row]);

  char value[16] = "";
  InfField f;
  if (infRowField(row, f)) {
    uint16_t v = editing ? menu.editValue : infFieldGet(inf, f);
    if (f == IF_DOSE_ML) snprintf(value, sizeof(value), "%u mL", v);
    else snprintf(value, sizeof(value), "%u", v);
  } else if (row == INF_ROW_DOSE) {
    snprintf(value, sizeof(value), "%u/%u", inf.dosesDone, inf.dosesTotal);
  }
  tft.setCursor(158 - 6 * strlen(value), y + 1);
  tft.print(value);
}

void drawMenuTitle(const char *title, const char *hint) {
  tft.fillRect(0, 0, 160, MENU_AREA_H, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(2, 1);
  tft.print(title);
  tft.setTextColor(COLOR_GREY);
  tft.setCursor(158 - 6 * strlen(hint), 1);
  tft.print(hint);
}

void drawMenuLine(int y, const String &text, uint16_t color) {
  tft.setTextColor(color);
  tft.setCursor(2, y);
  tft.print(text);
}

// ---- Events screen: newest first, "hh:mm type duration flow"
// Clock time is IST (UTC+5:30) when the boot's time is known, else "--:--".
void drawEvents() {
  EventRec list[EVT_RECENT];
  uint8_t n = eventsLog.copyRecent(list);
  menu.eventRows = n;
  drawMenuTitle("Events", "OK=back");
  if (!n) {
    drawMenuLine(16, "No unusual flow yet.", COLOR_GREY);
    return;
  }
  for (uint8_t row = 0; row < MENU_VISIBLE_ROWS && menu.eventTop + row < n; row++) {
    const EventRec &r = list[menu.eventTop + row];
    bool approx;
    int64_t base = logbook.bootEpoch(r.boot, approx);
    char when[8] = "--:--";
    if (base > 0) {
      int64_t ist = (base + r.upMs) / 1000 + 19800;  // UTC+5:30
      snprintf(when, sizeof(when), "%02d:%02d%s", (int)(ist / 3600 % 24), (int)(ist / 60 % 60), approx ? "~" : "");
    }
    char line[32];
    if (r.type == FE_FAST || r.type == FE_SLOW)
      snprintf(line, sizeof(line), "%-6s %-7s %4us %4.0f", when, flowEventName(r.type), r.durationS, r.peak);
    else
      snprintf(line, sizeof(line), "%-6s %-7s %4us", when, flowEventName(r.type), r.durationS);
    drawMenuLine(MENU_ROW_Y + 1 + row * MENU_ROW_H, line, r.type == FE_STALLED || r.type == FE_JUMP ? ST77XX_ORANGE : ST77XX_WHITE);
  }
}

// ---- Wi-Fi screen: two status lines, then WIFI_VISIBLE_ROWS rows
#define WIFI_ROW_Y (MENU_ROW_Y + 2 * MENU_ROW_H)
char wifiMsg[2][27];      // a short note shown in the status lines
uint32_t wifiMsgUntil = 0;

void wifiNote(const char *a, const char *b) {
  strlcpy(wifiMsg[0], a, sizeof(wifiMsg[0]));
  strlcpy(wifiMsg[1], b, sizeof(wifiMsg[1]));
  wifiMsgUntil = millis() + 4000;
}

void drawWifiStatus(bool force) {
  static char shownA[32], shownB[32];
  char a[32], b[32];
  uint16_t colorA = ST77XX_YELLOW, colorB = COLOR_GREY;
  tft.setTextSize(1);
  LOCK();
  bool wifi = g.wifi, synced = g.timeSynced;
  uint32_t okMs = g.cloudOkMs;
  int rssi = g.rssi;
  char ssid[33];
  strlcpy(ssid, g.wifiSsid, sizeof(ssid));
  uint8_t scan = wifiScanState;
  UNLOCK();
  if ((int32_t)(millis() - wifiMsgUntil) < 0) {
    strlcpy(a, wifiMsg[0], sizeof(a));
    strlcpy(b, wifiMsg[1], sizeof(b));
    colorB = ST77XX_YELLOW;
  } else {
    if (wifi) {
      snprintf(a, sizeof(a), "WiFi %.14s %ddBm", ssid, rssi);
      colorA = ST77XX_GREEN;
    } else {
      strlcpy(a, scan == WS_SCANNING ? "WiFi: scanning..." : "WiFi: not connected", sizeof(a));
    }
    // Cloud OK is separate: a captive portal connects but never answers the PUT.
    if (!wifi) strlcpy(b, "Cloud: offline", sizeof(b));
    else if (!synced) strlcpy(b, "Cloud: waiting for time", sizeof(b));
    else if (okMs && millis() - okMs < 10000) {
      strlcpy(b, "Cloud OK", sizeof(b));
      colorB = ST77XX_GREEN;
    } else {
      strlcpy(b, "Cloud: no reply", sizeof(b));
      colorB = ST77XX_ORANGE;
    }
  }
  if (force || strcmp(a, shownA)) {
    strlcpy(shownA, a, sizeof(shownA));
    tft.fillRect(0, MENU_ROW_Y, 160, MENU_ROW_H, ST77XX_BLACK);
    tft.setTextColor(colorA);
    tft.setCursor(2, MENU_ROW_Y + 1);
    tft.print(a);
  }
  if (force || strcmp(b, shownB)) {
    strlcpy(shownB, b, sizeof(shownB));
    tft.fillRect(0, MENU_ROW_Y + MENU_ROW_H, 160, MENU_ROW_H, ST77XX_BLACK);
    tft.setTextColor(colorB);
    tft.setCursor(2, MENU_ROW_Y + MENU_ROW_H + 1);
    tft.print(b);
  }
}

// One network: connected mark, name, saved tick, lock, signal bars.
void drawWifiRow(uint8_t row, const WifiEntry *e, bool connected, uint8_t scanState) {
  if (row < menu.wifiTop || row >= menu.wifiTop + WIFI_VISIBLE_ROWS) return;
  bool selected = row == menu.wifiRow;
  int y = WIFI_ROW_Y + (row - menu.wifiTop) * MENU_ROW_H;
  uint16_t fg = selected ? ST77XX_BLACK : ST77XX_WHITE;
  tft.fillRect(0, y, 160, MENU_ROW_H, selected ? ST77XX_CYAN : ST77XX_BLACK);
  tft.setTextColor(fg);
  if (!e) {
    tft.setCursor(2, y + 1);
    tft.print(scanState == WS_SCANNING ? "Scanning..." : scanState == WS_FAILED ? "Scan again (failed)" : "Scan again");
    return;
  }
  tft.setCursor(2, y + 1);
  tft.print(connected ? ">" : " ");
  char name[16];
  strlcpy(name, e->ssid, sizeof(name));  // 15 characters fit
  tft.setCursor(10, y + 1);
  tft.print(name);
  if (e->saved >= 0) {  // tick
    tft.drawLine(102, y + 4, 104, y + 6, fg);
    tft.drawLine(104, y + 6, 108, y + 1, fg);
  }
  if (e->secured) {  // lock: shackle over a body
    tft.drawRect(114, y + 1, 4, 4, fg);
    tft.fillRect(113, y + 4, 6, 4, fg);
  }
  uint8_t bars = wifiBars(e->rssi);
  for (uint8_t i = 0; i < 4; i++) {
    int h = 2 + 2 * i;
    if (i < bars) tft.fillRect(126 + i * 5, y + 8 - h, 3, h, fg);
    else tft.drawFastHLine(126 + i * 5, y + 7, 3, fg);
  }
}

void drawWifiRows() {
  WifiEntry list[WIFI_LIST_MAX];
  char ssid[33];
  LOCK();
  uint8_t n = wifiListN;
  memcpy(list, wifiList, sizeof(list));
  strlcpy(ssid, g.wifiSsid, sizeof(ssid));
  uint8_t scan = wifiScanState;
  UNLOCK();
  tft.setTextSize(1);
  for (uint8_t r = 0; r < n; r++) drawWifiRow(r, &list[r], ssid[0] && strcmp(ssid, list[r].ssid) == 0, scan);
  drawWifiRow(n, nullptr, false, scan);
  int used = (min<int>(n + 1 - menu.wifiTop, WIFI_VISIBLE_ROWS)) * MENU_ROW_H;
  if (used < WIFI_VISIBLE_ROWS * MENU_ROW_H)
    tft.fillRect(0, WIFI_ROW_Y + used, 160, WIFI_VISIBLE_ROWS * MENU_ROW_H - used, ST77XX_BLACK);
}

// The Wi-Fi screen while open: new scan results, status and the scanning row.
void refreshWifiScreen() {
  static uint32_t shownSeq = 0;
  static uint8_t shownScan = WS_NONE;
  LOCK();
  uint32_t seq = wifiListSeq;
  uint8_t scan = wifiScanState;
  UNLOCK();
  drawWifiStatus(false);
  if (seq != shownSeq || scan != shownScan) {
    shownSeq = seq;
    shownScan = scan;
    drawWifiRows();
  }
}

void drawMenu(const Config &live, const char *ip, bool forceAll) {
  static MenuScreen lastScreen = MENU_CLOSED;
  static uint8_t lastSelected = 0, lastTop = 0, lastInfRow = 0;
  bool listShown = menu.screen == MENU_LIST || menu.screen == MENU_EDIT;
  bool wasListShown = lastScreen == MENU_LIST || lastScreen == MENU_EDIT;
  bool infShown = menu.screen == MENU_INFUSION || menu.screen == MENU_INF_EDIT;
  bool wasInfShown = lastScreen == MENU_INFUSION || lastScreen == MENU_INF_EDIT;

  if (listShown && wasListShown && !forceAll && lastTop == menu.top) {
    // Only what changed, so the loop never waits long on the screen.
    if (lastSelected != menu.selected) drawMenuRow(lastSelected, live);
    drawMenuRow(menu.selected, live);
  } else if (listShown) {
    drawMenuTitle("Settings", "hold OK=back");
    for (uint8_t i = 0; i < ITEM_COUNT; i++) drawMenuRow(i, live);
  } else if (infShown && wasInfShown && !forceAll) {
    // Values and the Start/Pause label can change on any action: rows are cheap.
    drawInfStatus(false);
    for (uint8_t r = 0; r < INF_ROW_COUNT; r++) {
      if (r == menu.infRow || r == lastInfRow || r == INF_ROW_RUN || r == INF_ROW_DOSE || r == INF_ROW_DONE ||
          r == INF_ROW_TOTAL)
        drawInfRow(r);
    }
  } else if (infShown) {
    drawMenuTitle("Infusion", "hold OK=back");
    drawInfStatus(true);
    for (uint8_t r = 0; r < INF_ROW_COUNT; r++) drawInfRow(r);
  } else if (menu.screen == MENU_CONFIRM_VITALS) {
    LOCK();
    bool on = g.vitalsOn;
    UNLOCK();
    drawMenuTitle("Vitals", "");
    if (on) {
      drawMenuLine(16, "Turn vitals OFF?", ST77XX_WHITE);
      drawMenuLine(28, "Heart rate and SpO2 stop,", COLOR_GREY);
      drawMenuLine(38, "with their alarms. The", COLOR_GREY);
      drawMenuLine(48, "drip keeps being watched.", COLOR_GREY);
    } else {
      drawMenuLine(16, "Turn vitals ON?", ST77XX_WHITE);
      drawMenuLine(28, "Pulse oximeter restarts.", COLOR_GREY);
    }
    drawMenuLine(62, menu.confirmYes ? "UP/DOWN: > YES" : "UP/DOWN: > NO", ST77XX_YELLOW);
    drawMenuLine(72, "OK to confirm", COLOR_GREY);
  } else if (menu.screen == MENU_CONFIRM_RESET) {
    drawMenuTitle("Reset course", "");
    drawMenuLine(16, "Start a new infusion?", ST77XX_WHITE);
    drawMenuLine(28, "Timer and doses done go", COLOR_GREY);
    drawMenuLine(38, "to 0. Volume and total", COLOR_GREY);
    drawMenuLine(48, "are kept.", COLOR_GREY);
    drawMenuLine(62, menu.confirmYes ? "UP/DOWN: > YES" : "UP/DOWN: > NO", ST77XX_YELLOW);
    drawMenuLine(72, "OK to confirm", COLOR_GREY);
  } else if (menu.screen == MENU_INFO) {
    drawMenuTitle(MENU_LABELS[menu.selected], "OK=back");
    if (menu.selected == ITEM_BP) {
      drawMenuLine(16, "Off", ST77XX_WHITE);
      drawMenuLine(28, "Experimental trend", COLOR_GREY);
      drawMenuLine(38, "indicator, not a", COLOR_GREY);
      drawMenuLine(48, "measurement. Not in", COLOR_GREY);
      drawMenuLine(58, "this build.", COLOR_GREY);
    }
  } else if (menu.screen == MENU_EVENTS) {
    drawEvents();
  } else if (menu.screen == MENU_WIFI) {
    if (lastScreen != MENU_WIFI || forceAll) {
      drawMenuTitle("Wi-Fi", "hold OK=back");
      drawWifiStatus(true);
    } else {
      drawWifiStatus(false);
    }
    drawWifiRows();
  } else if (menu.screen == MENU_SHOW_IP) {
    drawMenuTitle("Network", "OK=back");
    drawMenuLine(16, "LAN IP", COLOR_GREY);
    drawMenuLine(26, ip[0] ? ip : "no WiFi", ST77XX_WHITE);
    drawMenuLine(42, "Hotspot", COLOR_GREY);
    drawMenuLine(52, String("VitalFlow-") + BED_ID, ST77XX_WHITE);
    drawMenuLine(62, WiFi.softAPIP().toString(), ST77XX_WHITE);
  } else if (menu.screen == MENU_CONFIRM_DEFAULTS) {
    drawMenuTitle("Factory defaults", "");
    drawMenuLine(16, "Clear all settings?", ST77XX_WHITE);
    drawMenuLine(28, "No order, +/-30%, low 10%", COLOR_GREY);
    drawMenuLine(38, "calibrated bottle size", COLOR_GREY);
    drawMenuLine(62, menu.confirmYes ? "UP/DOWN: > YES" : "UP/DOWN: > NO", ST77XX_YELLOW);
    drawMenuLine(72, "OK to confirm", COLOR_GREY);
  }
  lastScreen = menu.screen;
  lastSelected = menu.selected;
  lastTop = menu.top;
  lastInfRow = menu.infRow;
}

// ---- Infusion course: apply, persist, checkpoint
uint32_t infSavedRev = 0, infSavedMs = 0;
bool infSaveFailed = false;
bool infSkipStamp = false;  // the unsaved rev change came from the web or the clock: no local stamp

void printInfusion(const char *what) {
  Serial.printf("Infusion %s: state=%s elapsed=%lus dose=%umL doses=%u/%u rev=%lu startedAt=%llu%s\n", what,
                infStateName(inf.state), (unsigned long)inf.elapsedSec(millis()), inf.doseVolumeMl, inf.dosesDone,
                inf.dosesTotal, (unsigned long)inf.rev, (unsigned long long)inf.startedAt,
                inf.needsStart ? " (restored paused: Press Start)" : "");
}

// what = nullptr for the quiet 30 s checkpoint.
void saveInfusion(const char *what) {
  if (infusionSave(inf, millis())) {
    infSavedRev = inf.rev;
    infSavedMs = millis();
    if (what) printInfusion(what);
    infSaveFailed = false;
    infSkipStamp = false;
  } else {
    cfgWarning = true;
    infSaveFailed = true;
    infSavedMs = millis();  // serviceInfusion() waits 5 s before trying again
    Serial.println("Infusion NOT saved: NVS write failed.");
  }
}

uint64_t epochNowOrZero() {
  LOCK();
  bool synced = g.timeSynced;
  UNLOCK();
  return synced ? epochMs() : 0;
}

// The network that last worked, tried first after a reboot. Written only on a change.
void serviceWifiMemory() {
  static uint32_t last = 0;
  if (millis() - last < 2000) return;
  last = millis();
  char ssid[33];
  LOCK();
  strlcpy(ssid, g.wifiSsid, sizeof(ssid));
  bool changed = ssid[0] && strcmp(ssid, wifiLastGood) != 0;
  UNLOCK();
  if (!changed) return;
  Preferences p;
  if (p.begin("vfwifi", false)) {
    p.putString("last", ssid);
    p.end();
  }
  LOCK();
  strlcpy(wifiLastGood, ssid, sizeof(wifiLastGood));
  UNLOCK();
  Serial.printf("WiFi: last good network is now %s\n", ssid);
}

void stampLocal(SyncMeta &m, const char *key) {
  syncStampLocal(m, epochNowOrZero(), logbook.boot, millis());
  if (!syncMetaSave(key, m)) Serial.printf("Sync stamp %s NOT saved: NVS write failed.\n", key);
}

// Saves on every change and every 30 s while running; fills startedAt at NTP sync.
// A change made here on the unit (rev moved, not by the web) is stamped for sync.
void serviceInfusion() {
  uint64_t epoch = inf.startedAtPending ? epochNowOrZero() : 0;
  if (epoch && inf.clockSynced(millis(), epoch)) {
    infSkipStamp = true;  // not a change made by anyone
    saveInfusion("startedAt filled at clock sync");
  }
  if (infSaveFailed && millis() - infSavedMs < 5000) return;
  if (inf.rev != infSavedRev) {
    if (!infSkipStamp) stampLocal(metaInf, "inf");
    saveInfusion("saved");
  } else if (inf.state == INF_RUNNING && millis() - infSavedMs >= INF_SAVE_EVERY_MS) {
    saveInfusion(nullptr);
  }
}

// ---- Unusual flow events (flow_events.h)
enum FlowSim : uint8_t { FSIM_OFF, FSIM_FAST, FSIM_SLOW, FSIM_STALL, FSIM_JUMP };
uint8_t flowSim = FSIM_OFF;       // serial "flow sim ..."
uint32_t flowSimStartMs = 0;
FlowEventDetector flowDet;

void playAlertFlowEvent(uint8_t type) {  // medium priority: spoken phrase, else two mid tones
  if (sayAlert(type == FE_FAST ? SAY_FLOW_FAST : type == FE_SLOW ? SAY_FLOW_SLOW
                 : type == FE_STALLED ? SAY_FLOW_STOPPED : SAY_BAG_DISTURBED)) return;
  playTone(900, 150);
  playSilence(120);
  playTone(900, 150);
}

// Once a second from loop(). The simulation replaces only the detector's input;
// the alarms and the live data keep the real readings.
void serviceFlowEvents() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  State s;
  LOCK();
  s = g;
  UNLOCK();
  FlowInput in = {millis(), s.grossG, s.flowMlPerHr, s.hxConnected && s.tared, s.bottlePresent, s.bottleEmpty,
                  inf.state == INF_RUNNING, s.cfg.rxMlHr, s.cfg.devPct};
  if (flowSim != FSIM_OFF) {
    uint32_t t = millis() - flowSimStartMs;
    in.hxOk = in.present = true;
    in.empty = false;
    if (flowSim == FSIM_FAST) in.flowMlHr = in.rxMlHr * 2.0f;
    else if (flowSim == FSIM_SLOW) in.flowMlHr = in.rxMlHr * 0.3f + 2.0f;
    else if (flowSim == FSIM_STALL) {
      in.flowMlHr = 0;
      in.running = true;
    } else if (flowSim == FSIM_JUMP) {
      // A 25 g bump for one second, once the (simulated) bottle has been stable 10 s.
      in.grossG = 100.0f + ((t >= 11000 && t < 12000) ? 25.0f : 0.0f);
      if (t >= 20000) {
        flowSim = FSIM_OFF;
        Serial.println("flow sim jump: done (sim off)");
      }
    }
  }
  FlowEvent ev;
  if (!flowDet.update(in, ev)) return;
  EventRec r = {ev.startMs, logbook.boot, ev.type, 0, ev.durationS, ev.expectedFlow, ev.peakFlow};
  eventsLog.append(r);
  bannerEventType = ev.type;
  bannerEventMs = millis();
  playAlertFlowEvent(ev.type);
  Serial.printf("Unusual flow: %s (%us, flow %.1f mL/hr, order %u)%s\n", flowEventName(ev.type), ev.durationS,
                ev.peakFlow, ev.expectedFlow, flowSim ? " [simulated]" : "");
}

void printEvents() {
  EventRec list[EVT_RECENT];
  uint8_t n = eventsLog.copyRecent(list);
  Serial.printf("EVENTS %u shown, %lu waiting to upload\n", n, (unsigned long)eventsLog.backlog());
  for (uint8_t i = 0; i < n; i++) {
    Serial.printf("  boot %u +%lus %s %us peak %.1f order %u\n", list[i].boot, (unsigned long)(list[i].upMs / 1000),
                  flowEventName(list[i].type), list[i].durationS, list[i].peak, list[i].expected);
  }
}

// Vitals on/off from the TFT, serial or the web. Saved in NVS "vfvit".
// True when it changed.
bool setVitals(bool on, const char *from) {
  LOCK();
  bool was = g.vitalsOn;
  g.vitalsOn = on;
  UNLOCK();
  if (was == on) return false;
  Preferences p;
  if (p.begin("vfvit", false)) {
    p.putBool("on", on);
    p.end();
  }
  Serial.printf("Vitals %s (%s)\n", on ? "ON" : "OFF", from);
  return true;
}

void printSyncStatus() {
  ControlSnapshot r;
  int code;
  uint32_t ago;
  LOCK();
  r = ctlLast;
  code = ctlLastCode;
  ago = ctlLastMs ? millis() - ctlLastMs : 0;
  UNLOCK();
  Serial.printf("SYNC local  infusion rev=%lu updatedAt=%llu by=%s%s | cfg updatedAt=%llu by=%s%s\n",
                (unsigned long)inf.rev, (unsigned long long)metaInf.updatedAt, metaInf.byWeb ? "web" : "device",
                metaInf.pending ? " (pending NTP)" : "", (unsigned long long)metaCfg.updatedAt,
                metaCfg.byWeb ? "web" : "device", metaCfg.pending ? " (pending NTP)" : "");
  Serial.printf("SYNC local  vitalsOn=%d updatedAt=%llu by=%s%s | remote vitalsOn %s updatedAt=%llu\n", g.vitalsOn,
                (unsigned long long)metaVit.updatedAt, metaVit.byWeb ? "web" : "device",
                metaVit.pending ? " (pending NTP)" : "",
                !r.vitalsOn.present ? "absent" : !r.vitalsOn.valid ? "INVALID" : r.vitalsOn.v ? "true" : "false",
                (unsigned long long)r.vitalsOn.updatedAt);
  Serial.printf("SYNC remote last GET %d, %lus ago | infusion %s rev=%lu updatedAt=%llu | cfg %s updatedAt=%llu\n",
                code, (unsigned long)(ago / 1000),
                !r.inf.present ? "absent" : r.inf.valid ? infStateName(r.inf.state) : "INVALID", (unsigned long)r.inf.rev,
                (unsigned long long)r.inf.updatedAt, !r.cfg.present ? "absent" : r.cfg.valid ? "ok" : "INVALID",
                (unsigned long long)r.cfg.updatedAt);
}

void applyRemoteCfg(const RemoteCfg &r) {
  const uint16_t want[] = {r.rxMlHr, r.devPct, r.lowPct, r.volumeMl};
  static const ConfigField FIELDS[] = {CF_RX, CF_DEV, CF_LOW, CF_VOLUME};
  for (uint8_t i = 0; i < 4; i++) {
    LOCK();
    uint16_t have = configGet(g.cfg, FIELDS[i]);
    UNLOCK();
    // Only real changes: an unchanged bottle size keeps following the calibration.
    if (have == want[i]) continue;
    if (!configSaveField(FIELDS[i], want[i])) {
      cfgWarning = true;
      Serial.println("Web setting NOT saved: NVS write failed.");
      continue;
    }
    LOCK();
    configSet(g.cfg, FIELDS[i], want[i]);
    UNLOCK();
    Serial.printf("Setting from web: %s=%u\n", configKey(FIELDS[i]), want[i]);
  }
}

// Acts on one valid, fresh website test request and records the answer for testAck.
void runRemoteTest(const RemoteTest &t) {
  const char *r = "done";
  if (strcmp(t.kind, "say") == 0) {
    r = sayTestRun((uint8_t)testIdIndex(TEST_SAY_IDS, TEST_SAY_COUNT, t.id));
    Serial.printf("[TEST] say %s n=%lu -> %s\n", t.id, (unsigned long)t.n, r);
  } else {
    ledShowTest((uint8_t)testIdIndex(TEST_LED_IDS, TEST_LED_COUNT, t.id));
    Serial.printf("[TEST] led %s n=%lu -> done (GPIO%d)\n", t.id, (unsigned long)t.n, LED_PIN);
  }
  LOCK();
  g.testAckN = t.n;
  g.testAckR = r;
  UNLOCK();
}

// loop(): restamp changes made before NTP, apply newer web copies (held while an
// edit screen is open), and copy the course into the state the PUT reads.
void serviceSync() {
  static uint32_t last = 0;
  if (millis() - last < 250) return;
  last = millis();

  uint64_t epoch = epochNowOrZero();
  if (epoch) {
    SyncMeta *metas[] = {&metaInf, &metaCfg, &metaVit};
    const char *keys[] = {"inf", "cfg", "vit"};
    for (uint8_t i = 0; i < 3; i++) {
      if (!metas[i]->pending) continue;
      bool approx;
      int64_t bootEpoch = metas[i]->pendingBoot == logbook.boot ? 0 : logbook.bootEpoch(metas[i]->pendingBoot, approx);
      if (syncRestamp(*metas[i], logbook.boot, millis(), epoch, bootEpoch)) syncMetaSave(keys[i], *metas[i]);
    }
  }

  // Website hardware test: acted on once per request, and not held back by an open edit screen
  // (a request is only good for 30 s). Stale and invalid ones are not acknowledged.
  {
    static uint32_t lastTestN = 0;  // RAM only: after a reboot the 30 s rule stops an old request
    static uint64_t warnedTest = 1;
    RemoteTest t;
    LOCK();
    t = ctlInbox.test;
    UNLOCK();
    if (t.present && !t.valid && warnedTest != t.updatedAt) {
      warnedTest = t.updatedAt;
      Serial.println("[TEST] ignored: unknown kind or id, or n out of range");
    }
    if (t.valid && epoch && t.n != lastTestN) {
      bool run = testShouldRun(t.n, lastTestN, t.updatedAt, epoch, true);
      lastTestN = t.n;
      if (run) runRemoteTest(t);
      else Serial.printf("[TEST] skipped n=%lu (stale %lu s)\n", (unsigned long)t.n,
                         (unsigned long)((t.updatedAt > epoch ? t.updatedAt - epoch : epoch - t.updatedAt) / 1000));
    }
  }

  bool fresh;
  LOCK();
  fresh = ctlFresh;
  UNLOCK();
  if (fresh && !menu.isEditing()) {
    ControlSnapshot c;
    LOCK();
    c = ctlInbox;
    ctlFresh = false;
    UNLOCK();
    static uint64_t warnedInf = 1, warnedCfg = 1;  // log an invalid copy once
    if (c.inf.present && !c.inf.valid && warnedInf != c.inf.updatedAt) {
      warnedInf = c.inf.updatedAt;
      Serial.println("control/infusion ignored: missing or out-of-range field");
    }
    if (c.cfg.present && !c.cfg.valid && warnedCfg != c.cfg.updatedAt) {
      warnedCfg = c.cfg.updatedAt;
      Serial.println("control/cfg ignored: missing or out-of-range field");
    }
    if (c.inf.valid && remoteIsNewer(c.inf.updatedAt, c.inf.rev, metaInf, inf.rev, true)) {
      infApplyRemote(inf, c.inf, millis(), epoch);
      infSkipStamp = true;  // a web change, not one made on the unit
      syncTakeRemote(metaInf, c.inf.updatedAt);
      syncMetaSave("inf", metaInf);
      saveInfusion("from web");
      if (menu.screen == MENU_INFUSION) {  // show it at once
        Config live;
        LOCK();
        live = g.cfg;
        UNLOCK();
        drawMenu(live, "", true);
      }
    }
    if (c.vitalsOn.present && !c.vitalsOn.valid) {
      static uint64_t warnedVit = 1;
      if (warnedVit != c.vitalsOn.updatedAt) Serial.println("control/vitalsOn ignored: missing or invalid field");
      warnedVit = c.vitalsOn.updatedAt;
    }
    if (c.vitalsOn.valid && remoteIsNewer(c.vitalsOn.updatedAt, 0, metaVit, 0, false)) {
      setVitals(c.vitalsOn.v, "web");
      syncTakeRemote(metaVit, c.vitalsOn.updatedAt);
      syncMetaSave("vit", metaVit);
    }
    if (c.cfg.valid && remoteIsNewer(c.cfg.updatedAt, 0, metaCfg, 0, false)) {
      applyRemoteCfg(c.cfg);
      syncTakeRemote(metaCfg, c.cfg.updatedAt);
      syncMetaSave("cfg", metaCfg);
    }
  }

  LOCK();
  g.infSnap.state = inf.state;
  g.infSnap.elapsedSec = inf.elapsedSec(millis());
  g.infSnap.startedAt = inf.startedAt;
  g.infSnap.doseVolumeMl = inf.doseVolumeMl;
  g.infSnap.dosesTotal = inf.dosesTotal;
  g.infSnap.dosesDone = inf.dosesDone;
  g.infSnap.rev = inf.rev;
  g.infSnap.updatedAt = metaInf.updatedAt;
  g.infSnap.byWeb = metaInf.byWeb;
  UNLOCK();
}

void serviceMenu() {
  Config live;
  char ip[16];
  LOCK();
  live = g.cfg;
  memcpy(ip, g.ip, sizeof(ip));
  UNLOCK();

  MenuOutput out;
  LOCK();
  menu.wifiRows = wifiListN;
  UNLOCK();
  if (menu.screen == MENU_EVENTS) menu.eventRows = eventsLog.recentN;
  menu.tick(millis(), digitalRead(BTN_UP) == LOW, digitalRead(BTN_DOWN) == LOW, digitalRead(BTN_SELECT) == LOW, live, out,
            &inf);

  // Infusion actions and edits; serviceInfusion() saves them.
  if (out.infAction == INF_ACT_RUN) inf.toggleRun(millis(), epochNowOrZero());
  else if (out.infAction == INF_ACT_DOSE) inf.doseDone(millis());
  else if (out.infAction == INF_ACT_RESET) inf.reset();
  if (out.infSave && !inf.setField(out.infField, out.infValue, millis()))
    Serial.printf("Infusion edit rejected: field %u value %u\n", out.infField, out.infValue);

  if (out.toggleVitals) {
    LOCK();
    bool on = g.vitalsOn;
    UNLOCK();
    if (setVitals(!on, "TFT")) stampLocal(metaVit, "vit");
  }

  // Speaker test / LED test rows: the same tests as serial "spk" and "led". They block loop() until
  // done (speaker about 30 s: its own alarm sounds are paused, a website phrase meanwhile is "busy").
  // A menu test never writes testAck. Afterwards the menu is drawn again and its 30 s timer restarts.
  if (out.runTest != MT_NONE) {
    if (out.runTest == MT_SPEAKER) speakerTest(false, true);
    else ledTest(true);
    menu.keepOpen(millis());
    out.opened = true;  // full redraw of the list below
  }

  // Wi-Fi screen requests; netTask does the work.
  if (out.wifiOpened || out.wifiRescan) {
    LOCK();
    wifiScanRequest = true;
    wifiScanState = WS_SCANNING;
    UNLOCK();
  }
  if (out.wifiPick >= 0) {
    LOCK();
    WifiEntry e = out.wifiPick < wifiListN ? wifiList[out.wifiPick] : WifiEntry{};
    bool ok = e.ssid[0] && wifiCanJoin(e);
    if (ok) {
      wifiJoinEntry = e;
      wifiJoinRequest = true;
    }
    UNLOCK();
    if (!e.ssid[0]) {
      // the list changed under the cursor: nothing to do
    } else if (ok) {
      char line[27];
      snprintf(line, sizeof(line), "%.21s...", e.ssid);
      wifiNote("Joining", line);
    } else {
      wifiNote("Not saved - add in", "secrets.h and reflash");
    }
  }

  // A rejected or failed edit keeps the previous setting, so the alarms always run
  // on valid limits.
  if (out.saveField && configValueValid(out.field, out.value)) {
    if (configSaveField(out.field, out.value)) {
      LOCK();
      configSet(g.cfg, out.field, out.value);
      live = g.cfg;
      UNLOCK();
      Serial.printf("Setting saved: %s=%u\n", configKey(out.field), out.value);
      stampLocal(metaCfg, "cfg");
    } else {
      cfgWarning = true;
      Serial.println("Setting NOT saved: NVS write failed.");
    }
  }
  if (out.factoryReset) {
    if (configFactoryReset()) {
      LOCK();
      g.cfg = configDefaults();
      g.cfg.volumeMl = calibratedVolumeMl();
      live = g.cfg;
      UNLOCK();
      cfgWarning = false;
      Serial.println("Settings back to factory defaults.");
      stampLocal(metaCfg, "cfg");
    } else {
      cfgWarning = true;
      Serial.println("Factory defaults NOT applied: NVS write failed.");
    }
  }

  if (out.closed) {
    setupDisplayLayout();
  } else if (out.opened) {
    drawMenu(live, ip, true);
  } else if (out.changed) {
    drawMenu(live, ip, false);
  } else if (menu.screen == MENU_INFUSION || menu.screen == MENU_INF_EDIT) {
    drawInfStatus(false);  // the running timer; redraws only when the text changes
  } else if (menu.screen == MENU_WIFI) {
    refreshWifiScreen();
  }
}

// =====================================================================
// Setup / loop
// =====================================================================
void setupWiFiAndTime() {
  showBootStatus("WiFi", "Looking for saved networks...");
  // Hospital WiFi (station) plus the bedside hotspot (access point).
  WiFi.mode(WIFI_AP_STA);
  String apSsid = String("VitalFlow-") + BED_ID;
  if (WiFi.softAP(apSsid.c_str(), AP_PASSWORD)) {
    Serial.printf("Hotspot %s up: http://%s\n", apSsid.c_str(), WiFi.softAPIP().toString().c_str());
  } else {
    Serial.println("Hotspot failed to start (AP_PASSWORD needs 8+ characters).");
  }
  // 15 s at most, scan included. No saved network in range: no waiting at all,
  // straight to Home; netTask rescans every 30 s.
  uint32_t t0 = millis();
  wifiPublishScan(WiFi.scanNetworks(false));
  char prefer[33];
  strlcpy(prefer, wifiLastGood, sizeof(prefer));
  int pick = wifiPickAuto(wifiList, wifiListN, prefer);
  if (pick >= 0) {
    showBootStatus("WiFi", String("Connecting to ") + wifiList[pick].ssid + "...");
    wifiJoin(wifiList[pick], "boot");
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  } else {
    wifiJoinBlind(prefer);  // a hidden network can still join in the background
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi connected, IP %s, RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    showBootStatus("WiFi", "Connected", ST77XX_GREEN);
  } else {
    Serial.println("WiFi not connected; will keep retrying. Bedside unit works offline.");
    showBootStatus("WiFi", "Not connected - retrying", ST77XX_RED);
  }
  // UTC epoch for lastUpdated. SNTP keeps retrying in the background.
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.nist.gov");
  if (WiFi.status() == WL_CONNECTED) {
    showBootStatus("Time sync", "Syncing via NTP...");
    t0 = millis();
    while (time(nullptr) < 1700000000 && millis() - t0 < 8000) delay(200);
    Serial.println(time(nullptr) >= 1700000000 ? "Time synced." : "NTP not synced yet; pushes wait for it.");
  }
  delay(300);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nVitalFlow firmware v4 starting");
  if (strcmp(DATABASE_SECRET, "PASTE_DATABASE_SECRET_HERE") == 0) {
    Serial.println("WARNING: DATABASE_SECRET not set - every push will fail with 401.");
  }

  stateMutex = xSemaphoreCreateMutex();

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3);
  showBootStatus("VitalFlow", "A watchful eye");
  tft.setCursor(8, 62);
  tft.print("on every drip");
  ledStatus = LS_SETUP;
  ledService();

  pinMode(BTN_UP, INPUT_PULLUP);
  pinMode(BTN_DOWN, INPUT_PULLUP);
  pinMode(BTN_SELECT, INPUT_PULLUP);

  Wire.begin(I2C_SDA, I2C_SCL);
  setupSpeaker();
  {
    Preferences p;
    p.begin("dtcfg", true);
    buzzerMuted = p.getBool("mute", false);
    calEmptyG = p.getFloat("emptyG", calEmptyG);
    calFullG = p.getFloat("fullG", calFullG);
    Serial.printf("Calibration: empty %.1f g, full %.1f g\n", calEmptyG, calFullG);
    p.end();
    if (buzzerMuted) Serial.println("Buzzer muted (serial 'mute off' to restore).");
  }
  if (digitalRead(BTN_SELECT) == LOW) {  // SELECT held at power-on: speaker test, reset to leave
    Serial.println("SELECT held at power-on: LED and speaker test mode (reset to exit).");
    for (;;) {
      ledTest(true);
      speakerTest(false, true);
      showBootStatus("HW TEST", "done - repeating. Reset to exit", ST77XX_GREEN);
      delay(2000);
    }
  }
  cfgWarning = !configLoad(g.cfg);  // invalid or unreadable fields fall back to defaults
  if (!g.cfg.volumeSet) g.cfg.volumeMl = calibratedVolumeMl();
  Serial.printf("Settings: rate %u mL/hr, tolerance %u%%, low %u%%, bottle %u mL%s\n", g.cfg.rxMlHr, g.cfg.devPct,
                g.cfg.lowPct, g.cfg.volumeMl, cfgWarning ? " (NVS warning, using defaults)" : "");
  if (!infusionLoad(inf)) {
    cfgWarning = true;
    Serial.println("Infusion record unreadable: starting a fresh course.");
  }
  infSavedRev = inf.rev;
  printInfusion("loaded");
  syncMetaLoad("inf", metaInf);
  syncMetaLoad("cfg", metaCfg);
  syncMetaLoad("vit", metaVit);
  {
    Preferences p;
    g.vitalsOn = true;  // default: on
    if (p.begin("vfvit", true)) {
      g.vitalsOn = p.getBool("on", true);
      p.end();
    }
    if (!g.vitalsOn) Serial.println("Vitals are OFF (menu Vitals, serial 'vitals on' or the website to switch on).");
  }
  setupLoadCell();
  showBootStatus("Storage", "Mounting offline log...");
  logbook.begin();
  eventsLog.begin(logbook.ok);
  {
    Preferences p;
    if (p.begin("vfwifi", true)) {
      p.getString("last", wifiLastGood, sizeof(wifiLastGood));
      p.end();
    }
    Serial.printf("WiFi: %u saved network(s), last good '%s'\n", WIFI_NETS_COUNT, wifiLastGood);
  }
  setupWiFiAndTime();

  Serial.println("Rhythm model self-test:");
  Serial.println(rhythmSelfTest() ? "MODEL SELFTEST OK" : "MODEL SELFTEST FAILED");
  brain.begin();
  if (brain.out.baselineLearned) {
    Serial.printf("Patient baseline loaded: %d-%d bpm (serial 'baseline reset' for a new patient)\n",
                  brain.out.hrLow, brain.out.hrHigh);
  }

  setupDisplayLayout();
  xTaskCreatePinnedToCore(vitalsTask, "vitals", 8192, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(netTask, "net", 12288, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(webTask, "web", 8192, NULL, 1, NULL, 1);
  Serial.println("VitalFlow v4 up.");
}

// Averages the gross weight for 3 s and stores it as the empty or full point.
void calibrate(bool empty) {
  float sum = 0;
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 3000) {
    serviceLoadCell();
    LOCK();
    float gross = g.grossG;
    UNLOCK();
    sum += gross;
    n++;
    delay(100);
  }
  float avg = sum / n;
  if (!empty && avg < calEmptyG + 20.0f) {
    Serial.printf("CAL full rejected: %.1f g is not 20 g above empty (%.1f g)\n", avg, calEmptyG);
    return;
  }
  (empty ? calEmptyG : calFullG) = avg;
  Preferences p;
  p.begin("dtcfg", false);
  p.putFloat(empty ? "emptyG" : "fullG", avg);
  p.end();
  Serial.printf("CAL %s = %.1f g (empty %.1f g, full %.1f g, capacity %.1f mL)\n", empty ? "empty" : "full", avg,
                calEmptyG, calFullG, (calFullG - calEmptyG) / FLUID_DENSITY_G_PER_ML);
}

// Serial commands: "sim regular|irregular|unresponsive|off", "baseline reset", "inf show", "sync status",
// "vitals on|off", "flow sim fast|slow|stall|jump|off", "events show".
void serviceSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (line.length() < 64) line += c;
      continue;
    }
    line.trim();
    if (line == "sim regular") simMode = SIM_REGULAR;
    else if (line == "sim irregular") simMode = SIM_IRREGULAR;
    else if (line == "sim unresponsive") simMode = SIM_UNRESPONSIVE;
    else if (line == "sim off") simMode = SIM_OFF;
    else if (line == "baseline reset") baselineResetRequested = true;
    else if (line == "cal empty") calibrate(true);
    else if (line == "cal full") calibrate(false);
    else if (line == "cal show") Serial.printf("CAL empty=%.1f g full=%.1f g capacity=%.1f mL\n", calEmptyG, calFullG,
                                                (calFullG - calEmptyG) / FLUID_DENSITY_G_PER_ML);
    else if (line == "mute on") setMuted(true);
    else if (line == "mute off") setMuted(false);
    else if (line == "spk") speakerTest(false, false);
    else if (line == "spk long") speakerTest(true, false);
    else if (line == "led") ledTest(false);
    else if (line == "raw on") rawStream = true;
    else if (line == "raw off") rawStream = false;
    else if (line == "inf show") printInfusion("now");
    else if (line == "sync status") printSyncStatus();
    else if (line == "events show") printEvents();
    else if (line.startsWith("flow sim ")) {
      String what = line.substring(9);
      uint8_t sim = what == "fast" ? FSIM_FAST : what == "slow" ? FSIM_SLOW : what == "stall" ? FSIM_STALL
                  : what == "jump" ? FSIM_JUMP : FSIM_OFF;
      flowSim = sim;
      flowSimStartMs = millis();
      LOCK();
      uint16_t rx = g.cfg.rxMlHr;
      UNLOCK();
      if ((sim == FSIM_FAST || sim == FSIM_SLOW) && !rx) Serial.println("flow sim: fast/slow need an order: set Rate mL/hr in the menu");
      const char *after = sim == FSIM_FAST || sim == FSIM_SLOW ? "event after 60 s"
                        : sim == FSIM_STALL ? "event after 180 s" : sim == FSIM_JUMP ? "event after about 15 s" : "off";
      Serial.printf("flow sim %s: %s\n", sim ? what.c_str() : "off", after);
    }
    else if (line == "vitals on" || line == "vitals off") {
      if (setVitals(line == "vitals on", "serial")) stampLocal(metaVit, "vit");
    }
    if (line.length()) Serial.printf("cmd '%s' -> sim=%u\n", line.c_str(), simMode);
    line = "";
  }
}

void loop() {
  serviceLoadCell();
  serviceAlarmEngine();
  serviceMenu();
  serviceInfusion();
  serviceSync();
  serviceFlowEvents();
  serviceWifiMemory();
  updateDisplayAndAlarms();
  ledService();
  serviceSerial();
  logSecond();

  static uint32_t lastStat = 0;
  if (millis() - lastStat >= 5000) {
    lastStat = millis();
    State s;
    LOCK();
    s = g;
    UNLOCK();
    Serial.printf("STAT hx=%d tared=%d bottle=%d gross=%.1fg fluid=%.1fmL pct=%.0f empty=%d flow=%.1f | max=%d finger=%d sig=%s hr=%d(%d) spo2=%d(%d) | beats=%lu rr=%u rhythm=%s p=%.2f base=%u%% %d-%d oor=%d unresp=%d | wifi=%d time=%d http=%d\n",
                  s.hxConnected, s.tared, s.bottlePresent, s.grossG, s.fluidMl, s.percent, s.bottleEmpty,
                  s.flowMlPerHr, s.maxConnected, s.finger, signalName(s.signal), s.hr, s.hrValid, s.spo2, s.spo2Valid,
                  (unsigned long)beatDetections, brain.rr.n, rhythmName(s.ml.rhythm), s.ml.irregularProb, s.ml.baselinePct, s.ml.hrLow, s.ml.hrHigh,
                  s.ml.hrOutOfRange, s.ml.unresponsive, s.wifi,
                  s.timeSynced, s.lastHttp);
  }
  delay(5);
}
