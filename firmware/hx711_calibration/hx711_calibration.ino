/*
 * hx711_calibration: finds the HX711 counts-per-gram factor for the VitalFlow load cell.
 * Standalone: no TFT, no libraries, no Wi-Fi. Open the Serial Monitor at 115200, "Newline".
 *
 * Wiring (pins only): HX711 DT -> GPIO40, SCK -> GPIO41, VCC -> 3V3, GND -> GND.
 * Load cell: Red E+, Black E-, White A+, Green A-  (as recorded in DRIPTRACE_FACTS.md).
 * Arduino IDE: ESP32S3 Dev Module, PSRAM OPI, Flash 16MB, USB CDC On Boot = Disabled,
 *   Upload Mode = UART0, port = the UART USB port (COM3).
 *
 * Idea: the factor is raw counts per gram. Hang something of KNOWN mass, read how far the
 * raw value moved from the empty-hook reading, divide. Use more than one mass to check
 * the cell is linear. Every point is a (mass change, raw change) pair; the fit is a
 * straight line through zero.
 *
 * Commands (type, press Enter):
 *   z          zero: capture the EMPTY hook (do this first, and again if a few minutes pass)
 *   m <g>      hang a thing whose total mass is <g> grams, then capture a point (needs z)
 *   a          capture a base load of unknown mass, e.g. an empty bottle
 *   d <g>      then hang the same load plus <g> grams (a full bottle: +fluid mass; after
 *              draining 100 mL: -100.5) and capture a point relative to the base (needs a)
 *   f          fit all points, print the factor and the line to paste into the firmware
 *   w          show live weight for 15 s with the fitted factor (or the current -255.85)
 *   s          30 s survey: how many grams the fan moves the reading (sd and peak-to-peak)
 *   c          clear all points and references        h   this help
 *
 * Tips: let the load cell warm up ~10 minutes first; hang things gently so they do not
 * swing. Each capture waits 5 s, takes 100 readings (about 10 s) and uses the TRIMMED mean
 * (lowest and highest 20 % dropped), so gusts from a fan average out. Keep the fan, its
 * speed and its distance exactly as they will be at the venue while you calibrate.
 * Fluid mass = mL x 1.005 g/mL (saline), the same figure the main firmware uses.
 */
#include <Arduino.h>
#include <math.h>
#include <stdlib.h>

#define HX711_DT  40
#define HX711_SCK 41

#define DEFAULT_K   (-255.85f)  // factor in vitalflow_v4.ino today (load makes raw more negative)
#define CAP_SAMPLES 100        // about 10 s at the HX711's 10 readings per second
#define SETTLE_MS   5000
#define TRIM_FRAC   0.20f      // drop the lowest and highest 20 % of readings (fan gusts)
#define SURVEY_SAMPLES 300     // about 30 s for the s command
#define MAX_PTS     8

struct Pt { float dm; float draw; };
struct Stats { double mean, trimmed, sd, pp, drift; };  // before any function: the IDE puts prototypes above the first one
Pt pts[MAX_PTS];
int nPts = 0;
double zRaw = 0, aRaw = 0;
bool haveZ = false, haveA = false;
double kFit = 0;
bool haveK = false;

// ---------------- HX711 (no library), same read as all_hw_test.ino ----------------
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

bool hxNext(long &v, uint32_t timeoutMs) {  // waits for DT low (reading ready)
  uint32_t t = millis();
  while (digitalRead(HX711_DT) == HIGH) {
    if (millis() - t > timeoutMs) return false;
    delay(1);
  }
  v = hxReadRaw();
  return true;
}

double kNow() { return haveK ? kFit : DEFAULT_K; }

// Collect n readings into buf and compute mean, trimmed mean, sd and peak-to-peak.
static long buf[SURVEY_SAMPLES];

bool collect(int n, Stats &st) {
  double sum = 0, sum2 = 0, s1 = 0, s2 = 0;
  int n1 = 0, n2 = 0;
  long lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
  for (int i = 0; i < n; i++) {
    long v;
    if (!hxNext(v, 1000)) {
      Serial.println("[CAL] FAIL no data from the HX711 (check DT, SCK and VCC)");
      return false;
    }
    buf[i] = v;
    sum += v;
    sum2 += (double)v * v;
    if (v < lo) lo = v;
    if (v > hi) hi = v;
    if (i < n / 2) { s1 += v; n1++; } else { s2 += v; n2++; }
  }
  st.mean = sum / n;
  double var = sum2 / n - st.mean * st.mean;
  st.sd = var > 0 ? sqrt(var) : 0;
  st.pp = (double)hi - (double)lo;
  st.drift = s2 / n2 - s1 / n1;
  // trimmed mean: insertion sort (n <= 300), then average the middle part
  for (int i = 1; i < n; i++) {
    long k = buf[i];
    int j = i - 1;
    while (j >= 0 && buf[j] > k) { buf[j + 1] = buf[j]; j--; }
    buf[j + 1] = k;
  }
  int cut = (int)(n * TRIM_FRAC);
  double ts = 0;
  for (int i = cut; i < n - cut; i++) ts += buf[i];
  st.trimmed = ts / (n - 2 * cut);
  return true;
}

// Settle, then take CAP_SAMPLES readings. The trimmed mean is the captured value: gusts that
// push the bottle one way for a moment land in the discarded tails.
bool capture(double &mean) {
  Serial.printf("[CAL] settling %d s, keep it still...\n", SETTLE_MS / 1000);
  delay(SETTLE_MS);
  Serial.printf("[CAL] sampling %d readings (about %d s)...\n", CAP_SAMPLES, CAP_SAMPLES / 10);
  Stats st;
  if (!collect(CAP_SAMPLES, st)) return false;
  mean = st.trimmed;
  double gpc = 1.0 / fabs(kNow());
  Serial.printf("[CAL] value %.1f (trimmed mean; plain mean %.1f)\n", st.trimmed, st.mean);
  Serial.printf("[CAL] noise sd %.1f counts (%.2f g), peak-to-peak %.1f counts (%.2f g), drift %.1f counts (%.2f g)\n",
                st.sd, st.sd * gpc, st.pp, st.pp * gpc, st.drift, st.drift * gpc);
  if (st.sd * gpc > 1.5)
    Serial.println("[CAL] WARN noisy (sd over 1.5 g): the bottle is swinging in the air flow. Shield it from the fan or capture again.");
  if (fabs(st.drift) * gpc > 3.0)
    Serial.println("[CAL] WARN the reading was still moving (swinging or settling). Wait and capture again.");
  return true;
}

// s command: 30 s survey of how much the fan moves the reading, with whatever is hanging now.
void survey() {
  Serial.printf("[CAL] 30 s survey with the fan running and the current load, factor %.2f counts/g%s\n", kNow(),
                haveK ? " (fitted)" : " (current firmware value)");
  Stats st;
  if (!collect(SURVEY_SAMPLES, st)) return;
  double gpc = 1.0 / fabs(kNow());
  Serial.printf("[CAL] sd %.2f g, peak-to-peak %.2f g, drift over 30 s %.2f g (trimmed mean %.1f counts)\n", st.sd * gpc,
                st.pp * gpc, st.drift * gpc, st.trimmed);
  Serial.println("[CAL] use these numbers to set the flow and empty-bottle thresholds for the venue.");
}

void addPoint(float dm, double draw) {
  if (nPts >= MAX_PTS) {
    Serial.println("[CAL] point table full (8). Type f to fit or c to clear.");
    return;
  }
  pts[nPts].dm = dm;
  pts[nPts].draw = (float)draw;
  nPts++;
  Serial.printf("[CAL] point %d: mass change %.1f g, raw change %.1f counts, %.2f counts/g\n", nPts, dm, draw,
                draw / dm);
}

void fitReport() {
  if (nPts == 0) {
    Serial.println("[CAL] no points yet. Use z then m <g>, or a then d <g>.");
    return;
  }
  double sxy = 0, sxx = 0;
  for (int i = 0; i < nPts; i++) {
    sxy += (double)pts[i].dm * pts[i].draw;
    sxx += (double)pts[i].dm * pts[i].dm;
  }
  kFit = sxy / sxx;
  haveK = true;
  double kmin = 1e30, kmax = -1e30, worst = 0;
  Serial.println("[CAL] point   mass(g)   raw change   counts/g   implied(g)   error(g)");
  for (int i = 0; i < nPts; i++) {
    double ki = pts[i].draw / pts[i].dm;
    double implied = pts[i].draw / kFit;
    double err = implied - pts[i].dm;
    if (ki < kmin) kmin = ki;
    if (ki > kmax) kmax = ki;
    if (fabs(err) > worst) worst = fabs(err);
    Serial.printf("[CAL] %5d  %8.1f  %11.1f  %9.2f  %10.1f  %8.2f\n", i + 1, pts[i].dm, pts[i].draw, ki, implied, err);
  }
  Serial.printf("[CAL] FACTOR %.2f counts per gram (fit through zero over %d point%s)\n", kFit, nPts, nPts > 1 ? "s" : "");
  if (nPts > 1) {
    double spread = (kmax - kmin) / fabs(kFit) * 100.0;
    Serial.printf("[CAL] spread between points %.1f %% (worst error %.2f g)\n", spread, worst);
    if (spread > 3.0)
      Serial.println("[CAL] WARN points disagree by more than 3 %: a mass is wrong (nominal fill?), the load was moving, or the cell is not linear.");
  } else {
    Serial.println("[CAL] only one point: add a second, different mass (m or d) to check linearity.");
  }
  if (kFit > 0)
    Serial.println("[CAL] WARN the factor is POSITIVE. vitalflow_v4 expects load to make raw more negative: swap the white (A+) and green (A-) wires, then repeat z and the points.");
  Serial.printf("[CAL] paste into vitalflow_v4.ino:  const float HX_COUNTS_PER_GRAM = %.2ff;\n", kFit);
  Serial.println("[CAL] and the same value in src/lib/constants.js HX711_CALIBRATION (the dashboard).");
}

void liveWeight() {
  if (!haveZ) {
    Serial.println("[CAL] do z first (empty hook).");
    return;
  }
  Serial.printf("[CAL] live weight for 15 s with %.2f counts/g%s\n", kNow(), haveK ? " (fitted)" : " (current firmware value)");
  for (int s = 0; s < 15; s++) {
    double sum = 0;
    int n = 0;
    for (int i = 0; i < 10; i++) {
      long v;
      if (!hxNext(v, 1000)) {
        Serial.println("[CAL] FAIL no data from the HX711");
        return;
      }
      sum += v;
      n++;
    }
    Serial.printf("[CAL] %.1f g\n", ((sum / n) - zRaw) / kNow());
  }
}

void help() {
  Serial.println("[CAL] z=zero (empty hook)  m <g>=known total mass  a=base load  d <g>=base plus <g>");
  Serial.println("[CAL] f=fit and print factor  w=live weight  s=30 s fan-noise survey  c=clear  h=help");
}

void handleLine(char *s) {
  while (*s == ' ') s++;
  char cmd = *s;
  float arg = (cmd && s[1]) ? (float)atof(s + 1) : 0.0f;
  double m;
  if (cmd == 'z') {
    if (capture(m)) { zRaw = m; haveZ = true; Serial.println("[CAL] zero stored (hook empty = 0 g)."); }
  } else if (cmd == 'm') {
    if (!haveZ) Serial.println("[CAL] do z first (empty hook).");
    else if (arg <= 0) Serial.println("[CAL] give the total mass in grams, e.g. m 116.5");
    else if (capture(m)) addPoint(arg, m - zRaw);
  } else if (cmd == 'a') {
    if (capture(m)) { aRaw = m; haveA = true; Serial.println("[CAL] base load stored. Now hang the load plus the extra mass and type d <g>."); }
  } else if (cmd == 'd') {
    if (!haveA) Serial.println("[CAL] do a first (base load).");
    else if (arg == 0) Serial.println("[CAL] give the mass change in grams, e.g. d 100.5 (negative if you removed fluid)");
    else if (capture(m)) addPoint(arg, m - aRaw);
  } else if (cmd == 'f') {
    fitReport();
  } else if (cmd == 's') {
    survey();
  } else if (cmd == 'w') {
    liveWeight();
  } else if (cmd == 'c') {
    nPts = 0; haveZ = haveA = haveK = false;
    Serial.println("[CAL] cleared.");
  } else if (cmd == 'h' || cmd == '?') {
    help();
  } else if (cmd) {
    Serial.println("[CAL] unknown command, type h");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  pinMode(HX711_SCK, OUTPUT);
  digitalWrite(HX711_SCK, LOW);
  pinMode(HX711_DT, INPUT);
  Serial.println("\n[CAL] hx711_calibration starting (DT=GPIO40, SCK=GPIO41)");
  long v;
  if (hxNext(v, 2000)) Serial.printf("[CAL] PASS HX711 answers, raw %ld. Let it warm up ~10 min, then type z with the hook EMPTY.\n", v);
  else Serial.println("[CAL] FAIL no data from the HX711 (check DT, SCK and VCC)");
  help();
}

void loop() {
  static char buf[24];
  static int n = 0;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      buf[n] = 0;
      if (n) handleLine(buf);
      n = 0;
    } else if (n < (int)sizeof(buf) - 1) {
      buf[n++] = ch;
    }
  }
  delay(5);
}
