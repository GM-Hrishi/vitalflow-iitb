#pragma once
/*
 * VitalFlow alarm rules and settings limits. Pure C++ with no Arduino calls, so
 * tests/rules_test.cpp can run it on a PC.
 *
 * evaluate() is a port of deriveAlerts() in src/lib/severity.js plus the
 * flow-stopped grace in applyFlowStoppedGrace() in src/lib/flowHistory.js. Kind
 * names and order match the dashboard: critical first, then caution, each in
 * declaration order.
 *
 * Deliberate differences from severity.js, see FIRMWARE_QUESTIONS.md:
 *   Q2  rx = 0 raises no flow alarm (the dashboard falls back to 20..180 mL/hr).
 *   Q6  the flow-stopped grace restarts for each new bottle, as the nurse app's
 *       MonitorService does (flowHistory.js does not restart it).
 * Offline is a dashboard concept (no publish for 15 s), so it is not here.
 *
 * Arithmetic uses double so edge cases compare exactly as they do in JavaScript.
 */
#include <stdint.h>

// ---------------------------------------------------------------- settings
const uint16_t CFG_RX_MIN = 0, CFG_RX_MAX = 999, CFG_RX_DEFAULT = 0;  // 0 = no order set
const uint16_t CFG_DEV_MIN = 5, CFG_DEV_MAX = 80, CFG_DEV_DEFAULT = 30;
const uint16_t CFG_LOW_MIN = 1, CFG_LOW_MAX = 50, CFG_LOW_DEFAULT = 10;
const uint16_t CFG_VOL_MIN = 50, CFG_VOL_MAX = 5000, CFG_VOL_DEFAULT = 100;  // v3's default calibration

enum ConfigField : uint8_t { CF_RX, CF_DEV, CF_LOW, CF_VOLUME };

struct Config {
  uint16_t rxMlHr;
  uint16_t devPct;
  uint16_t lowPct;
  uint16_t volumeMl;
  // False until the user confirms a bottle size. While false, capacity comes
  // from the calibration exactly as in v3, and volumeMl just reports it.
  bool volumeSet;
};

inline Config configDefaults() {
  Config c = {CFG_RX_DEFAULT, CFG_DEV_DEFAULT, CFG_LOW_DEFAULT, CFG_VOL_DEFAULT, false};
  return c;
}

inline void configLimits(ConfigField f, uint16_t &lo, uint16_t &hi) {
  switch (f) {
    case CF_RX: lo = CFG_RX_MIN; hi = CFG_RX_MAX; break;
    case CF_DEV: lo = CFG_DEV_MIN; hi = CFG_DEV_MAX; break;
    case CF_LOW: lo = CFG_LOW_MIN; hi = CFG_LOW_MAX; break;
    default: lo = CFG_VOL_MIN; hi = CFG_VOL_MAX; break;
  }
}

inline bool configValueValid(ConfigField f, int32_t value) {
  uint16_t lo, hi;
  configLimits(f, lo, hi);
  return value >= lo && value <= hi;
}

inline uint16_t configGet(const Config &c, ConfigField f) {
  switch (f) {
    case CF_RX: return c.rxMlHr;
    case CF_DEV: return c.devPct;
    case CF_LOW: return c.lowPct;
    default: return c.volumeMl;
  }
}

// Rejects anything out of range and keeps the old value.
inline bool configSet(Config &c, ConfigField f, int32_t value) {
  if (!configValueValid(f, value)) return false;
  uint16_t v = (uint16_t)value;
  switch (f) {
    case CF_RX: c.rxMlHr = v; break;
    case CF_DEV: c.devPct = v; break;
    case CF_LOW: c.lowPct = v; break;
    default: c.volumeMl = v; c.volumeSet = true; break;
  }
  return true;
}

// ---------------------------------------------------------------- empty bottle
// Drift-tolerant empty detection for the HX711 scale. Bench numbers behind it
// (docs/hardware/HARDWARE_FACTS.md and the R2 bench run):
//   drift about 6 g in 60 s on the latest run, older runs up to 11 g peak-to-peak
//   in 60 s (+/- 5.5 g); sample noise about 1 g; 10.9 samples/s.
// So the limit sits at least 7 g of fluid above the calibrated empty weight, which
// still alarms when an empty bottle has drifted up by 7 g. A bottle that has drifted
// down by 7 g alarms up to 14 mL early, the safe direction. The debounce needs about
// 3 s of consecutive samples, so a bump or a noise spike changes nothing.
const double EMPTY_DRIFT_MARGIN_G = 7.0;
const uint8_t EMPTY_DEBOUNCE_SAMPLES = 33;  // 33 samples at 10.9 sps = about 3 s

// Fluid (mL) at or below which a bottle counts as empty: the percent rule, but
// never less than the drift margin. Only small bottles reach the margin.
inline double emptyLimitMl(double capacityMl, double emptyAtPct, double densityGPerMl) {
  const double byPercent = capacityMl * emptyAtPct / 100.0;
  const double byDrift = EMPTY_DRIFT_MARGIN_G / densityGPerMl;
  return byPercent > byDrift ? byPercent : byDrift;
}

// Changes state only after EMPTY_DEBOUNCE_SAMPLES consecutive samples disagree
// with it, in either direction, so a reading at the limit cannot flap the alarm.
struct EmptyDetector {
  bool empty = false;
  uint8_t run = 0;

  bool update(bool belowLimit) {
    run = belowLimit == empty ? 0 : run + 1;
    if (run >= EMPTY_DEBOUNCE_SAMPLES) {
      empty = belowLimit;
      run = 0;
    }
    return empty;
  }
  void reset() {
    empty = false;
    run = 0;
  }
};

// ---------------------------------------------------------------- alarms
const double RULE_FLOW_STOPPED_ML_PER_HR = 1;     // constants.js FLOW_STOPPED_ML_PER_HR
const double RULE_BOTTLE_EMPTY_PERCENT = 2;       // constants.js BOTTLE_EMPTY_PERCENT
const double RULE_HR_LOW_BELOW = 50;              // constants.js HR_LOW_BELOW
const double RULE_HR_STRESSED_ABOVE = 120;        // constants.js HR_STRESSED_ABOVE
const uint32_t RULE_FLOW_STOPPED_GRACE_MS = 60000;  // flowHistory.js FLOW_STOPPED_GRACE_MS

enum AlarmKind : uint8_t {
  ALARM_PATIENT_UNRESPONSIVE,
  ALARM_HR_LOW,
  ALARM_HR_HIGH,
  ALARM_IRREGULAR_RHYTHM,
  ALARM_HR_OUT_OF_RANGE,
  ALARM_BOTTLE_EMPTY,
  ALARM_FLOW_STOPPED,
  ALARM_FLOW_HIGH,
  ALARM_FLOW_LOW,
  ALARM_LOW_VOLUME,
  ALARM_KIND_COUNT
};

inline const char *alarmKindName(AlarmKind k) {
  switch (k) {
    case ALARM_PATIENT_UNRESPONSIVE: return "patient-unresponsive";
    case ALARM_HR_LOW: return "hr-low";
    case ALARM_HR_HIGH: return "hr-high";
    case ALARM_IRREGULAR_RHYTHM: return "irregular-rhythm";
    case ALARM_HR_OUT_OF_RANGE: return "hr-out-of-range";
    case ALARM_BOTTLE_EMPTY: return "bottle-empty";
    case ALARM_FLOW_STOPPED: return "flow-stopped";
    case ALARM_FLOW_HIGH: return "flow-high";
    case ALARM_FLOW_LOW: return "flow-low";
    case ALARM_LOW_VOLUME: return "low-volume";
    default: return "";
  }
}

inline bool alarmIsCritical(AlarmKind k) {
  return k == ALARM_PATIENT_UNRESPONSIVE || k == ALARM_HR_LOW || k == ALARM_BOTTLE_EMPTY ||
         k == ALARM_FLOW_STOPPED;
}

struct AlarmSet {
  uint8_t count;
  AlarmKind kinds[ALARM_KIND_COUNT];

  bool has(AlarmKind k) const {
    for (uint8_t i = 0; i < count; i++) {
      if (kinds[i] == k) return true;
    }
    return false;
  }
};

// One bed reading, named after the fields severity.js reads.
struct Reading {
  double bottlePercentRemaining;
  bool bottleEmpty;
  bool bottlePresent = true;  // false = no bottle on the hook: no line alarms (vitals still run)
  double flowRateMlPerHr;
  bool hasHeartRate;      // heartRate is present
  double heartRate;
  bool rhythmIrregular;   // rhythm === 'irregular'
  bool hrOutOfRange;
  bool hasHrLow;          // hrLow is present (patient range learned)
  bool unresponsive;
  uint32_t flowingAtMs;   // last time flow was above the stopped limit, see noteFlowing()
};

// Keeps Reading::flowingAtMs. Start it at boot time, which plays the part of the
// oldest history sample in applyFlowStoppedGrace(). An empty bottle or empty hook
// keeps restarting it, so a newly hung bottle gets the full grace.
inline uint32_t noteFlowing(uint32_t flowingAtMs, double flowMlPerHr, bool bottleEmpty, uint32_t nowMs) {
  return (flowMlPerHr > RULE_FLOW_STOPPED_ML_PER_HR || bottleEmpty) ? nowMs : flowingAtMs;
}

inline AlarmSet evaluate(const Reading &r, const Config &cfg, uint32_t nowMs) {
  AlarmKind critical[ALARM_KIND_COUNT], caution[ALARM_KIND_COUNT];
  uint8_t nCritical = 0, nCaution = 0;

  if (r.unresponsive) critical[nCritical++] = ALARM_PATIENT_UNRESPONSIVE;
  if (r.hasHeartRate && r.heartRate < RULE_HR_LOW_BELOW) {
    critical[nCritical++] = ALARM_HR_LOW;
  } else if (r.hasHeartRate && r.heartRate > RULE_HR_STRESSED_ABOVE) {
    caution[nCaution++] = ALARM_HR_HIGH;
  }
  if (r.rhythmIrregular) caution[nCaution++] = ALARM_IRREGULAR_RHYTHM;
  if (r.hrOutOfRange && r.hasHeartRate && r.hasHrLow) caution[nCaution++] = ALARM_HR_OUT_OF_RANGE;

  const double pct = r.bottlePercentRemaining;
  const double flow = r.flowRateMlPerHr;

  if (!r.bottlePresent) {
    // Nothing hangs on the hook, so there is no line to judge: no empty, stopped, flow or volume alarm.
  } else if (r.bottleEmpty || pct <= RULE_BOTTLE_EMPTY_PERCENT) {
    // An empty bottle explains a stopped line, so line alarms end here.
    critical[nCritical++] = ALARM_BOTTLE_EMPTY;
  } else {
    // Held back until flow has read zero for the grace time (wraps safely with millis()).
    if (flow <= RULE_FLOW_STOPPED_ML_PER_HR && (uint32_t)(nowMs - r.flowingAtMs) >= RULE_FLOW_STOPPED_GRACE_MS) {
      critical[nCritical++] = ALARM_FLOW_STOPPED;
    }
    if (flow > RULE_FLOW_STOPPED_ML_PER_HR && cfg.rxMlHr > 0) {
      const double ratio = flow / (double)cfg.rxMlHr;
      const double band = (double)cfg.devPct / 100.0;
      if (ratio > 1 + band) {
        caution[nCaution++] = ALARM_FLOW_HIGH;
      } else if (ratio < 1 - band) {
        caution[nCaution++] = ALARM_FLOW_LOW;
      }
    }
    if (pct < (double)cfg.lowPct) caution[nCaution++] = ALARM_LOW_VOLUME;
  }

  AlarmSet out;
  out.count = 0;
  for (uint8_t i = 0; i < nCritical; i++) out.kinds[out.count++] = critical[i];
  for (uint8_t i = 0; i < nCaution; i++) out.kinds[out.count++] = caution[i];
  return out;
}
