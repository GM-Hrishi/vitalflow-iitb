#pragma once
/*
 * Website -> device sync (docs/CONTRACT.md, "control/<bed>" and "Conflict rule").
 * Pure C++ with no Arduino calls, so tests/sync_merge_test.cpp can run it on a PC.
 *
 *   parseControl()   reads the GET of control/<bed>.json. Each sub-object is
 *                    found by matching its braces first, then its own fields
 *                    (updatedAt, rev, ...) are read inside it only.
 *   remoteIsNewer()  last write wins by updatedAt; for infusion a tie goes to the
 *                    higher rev; any other tie keeps the device's copy.
 *   SyncMeta         the local updatedAt of one sub-object. A change made before
 *                    NTP is "pending" (boot id + millis) and is restamped once the
 *                    clock syncs.
 *   infApplyRemote() applies a web infusion through the same state machine as
 *                    the TFT, then takes the web's rev.
 *
 * Nothing here has been run against the real database yet: PC tests only.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rules.h"
#include "infusion.h"

// ---------------------------------------------------------------- JSON reading
// Just enough JSON for Firebase's compact output: objects, strings with escapes,
// numbers, true/false/null. [p, end) is never read past.

inline const char *jsonWs(const char *p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
  return p;
}

// Past one string starting at '"', or nullptr if unterminated.
inline const char *jsonSkipString(const char *p, const char *end) {
  for (p++; p < end; p++) {
    if (*p == '\\') p++;
    else if (*p == '"') return p + 1;
  }
  return nullptr;
}

// Past one value of any kind, or nullptr if malformed.
inline const char *jsonSkipValue(const char *p, const char *end) {
  p = jsonWs(p, end);
  if (p >= end) return nullptr;
  if (*p == '"') return jsonSkipString(p, end);
  if (*p == '{' || *p == '[') {
    int depth = 0;
    while (p < end) {
      if (*p == '"') {
        p = jsonSkipString(p, end);
        if (!p) return nullptr;
        continue;
      }
      if (*p == '{' || *p == '[') depth++;
      if (*p == '}' || *p == ']') {
        if (--depth == 0) return p + 1;
      }
      p++;
    }
    return nullptr;
  }
  const char *s = p;
  while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\r' && *p != '\n' && *p != '\t') p++;
  return p > s ? p : nullptr;
}

// The value of `key` among the members of the object at obj ('{'), or nullptr.
inline const char *jsonFind(const char *obj, const char *end, const char *key) {
  const char *p = jsonWs(obj, end);
  if (p >= end || *p != '{') return nullptr;
  p++;
  const size_t klen = strlen(key);
  for (;;) {
    p = jsonWs(p, end);
    if (p >= end || *p == '}') return nullptr;
    if (*p != '"') return nullptr;
    const char *k = p + 1;
    const char *ke = jsonSkipString(p, end);
    if (!ke) return nullptr;
    bool match = (size_t)(ke - 1 - k) == klen && memcmp(k, key, klen) == 0;
    p = jsonWs(ke, end);
    if (p >= end || *p != ':') return nullptr;
    p = jsonWs(p + 1, end);
    if (match) return p;
    p = jsonSkipValue(p, end);
    if (!p) return nullptr;
    p = jsonWs(p, end);
    if (p < end && *p == ',') p++;
  }
}

// The member `key` as an object range; false if absent, null or not an object.
inline bool jsonSubObject(const char *obj, const char *end, const char *key, const char *&ob, const char *&oe) {
  const char *v = jsonFind(obj, end, key);
  if (!v || *v != '{') return false;
  const char *e = jsonSkipValue(v, end);
  if (!e) return false;
  ob = v;
  oe = e;
  return true;
}

inline bool jsonNumber(const char *obj, const char *end, const char *key, double &out) {
  const char *v = jsonFind(obj, end, key);
  if (!v || !(*v == '-' || (*v >= '0' && *v <= '9'))) return false;
  char buf[32];
  size_t n = 0;
  while (v + n < end && n < sizeof(buf) - 1 && v[n] && strchr("+-.0123456789eE", v[n])) n++;
  memcpy(buf, v, n);
  buf[n] = 0;
  char *stop;
  out = strtod(buf, &stop);
  return stop != buf;
}

// An integer in lo..hi (a fraction does not count).
inline bool jsonInt(const char *obj, const char *end, const char *key, double lo, double hi, double &out) {
  return jsonNumber(obj, end, key, out) && out >= lo && out <= hi && out == (double)(int64_t)out;
}

inline bool jsonBool(const char *obj, const char *end, const char *key, bool &out) {
  const char *v = jsonFind(obj, end, key);
  if (!v) return false;
  if (end - v >= 4 && memcmp(v, "true", 4) == 0) { out = true; return true; }
  if (end - v >= 5 && memcmp(v, "false", 5) == 0) { out = false; return true; }
  return false;
}

// A string without escapes, up to cap - 1 characters.
inline bool jsonString(const char *obj, const char *end, const char *key, char *out, size_t cap) {
  const char *v = jsonFind(obj, end, key);
  if (!v || *v != '"') return false;
  const char *e = jsonSkipString(v, end);
  if (!e) return false;
  size_t n = (size_t)(e - 1 - (v + 1));
  if (n >= cap || memchr(v + 1, '\\', n)) return false;
  memcpy(out, v + 1, n);
  out[n] = 0;
  return true;
}

// ---------------------------------------------------------------- control/<bed>
const double SYNC_MAX_EPOCH_MS = 4102444800000.0;  // year 2100: anything later is garbage

struct RemoteInfusion {
  bool present = false;  // the sub-object exists
  bool valid = false;    // every field present and in range
  InfState state = INF_IDLE;
  uint16_t doseVolumeMl = 0;
  uint8_t dosesTotal = 0, dosesDone = 0;
  uint32_t rev = 0;
  uint64_t updatedAt = 0;
};

struct RemoteCfg {
  bool present = false, valid = false;
  uint16_t rxMlHr = 0, devPct = 0, lowPct = 0, volumeMl = 0;
  uint64_t updatedAt = 0;
};

struct RemoteFlag {  // vitalsOn {v}, bpOn {v}
  bool present = false, valid = false;
  bool v = false;
  uint64_t updatedAt = 0;
};

// One-shot hardware test from the website (control/<bed>/test, see docs/CONTRACT.md).
struct RemoteTest {
  bool present = false, valid = false;
  char kind[4] = "";   // "say" | "led"
  char id[16] = "";    // phrase id or colour name
  uint32_t n = 0;      // new for every tap: 1..2147483647
  uint64_t updatedAt = 0;
};

struct ControlSnapshot {
  RemoteInfusion inf;
  RemoteCfg cfg;
  RemoteFlag vitalsOn;
  RemoteTest test;
};

// Same order as enum SayId in the sketch and PHRASES in voice_alerts_test/make_voice_clips.py.
static const char *const TEST_SAY_IDS[] = {"fluid_low", "bag_empty", "flow_fast", "flow_slow", "flow_stopped", "bag_disturbed",
                                           "hr_low",    "hr_high",   "spo2_low",  "irregular", "unresponsive"};
const uint8_t TEST_SAY_COUNT = 11;
static const char *const TEST_LED_IDS[] = {"red", "orange", "purple", "white", "blue", "green"};
const uint8_t TEST_LED_COUNT = 6;
const uint64_t TEST_MAX_AGE_MS = 30000;

// Index of `id` in a list, -1 if it is not there.
inline int testIdIndex(const char *const *list, uint8_t count, const char *id) {
  for (uint8_t i = 0; i < count; i++)
    if (strcmp(list[i], id) == 0) return i;
  return -1;
}

// Run a test request only if the clock is synced, `n` is new, and the request is at most 30 s
// old (or at most 30 s in the future) by the unit's clock. The caller sets lastN = n whether it
// runs or is skipped, so a request is looked at once.
inline bool testShouldRun(uint32_t n, uint32_t lastN, uint64_t updatedAt, uint64_t epochNow, bool clockSynced) {
  if (!clockSynced || epochNow == 0 || n == lastN) return false;
  if (updatedAt > epochNow) return updatedAt - epochNow <= TEST_MAX_AGE_MS;
  return epochNow - updatedAt <= TEST_MAX_AGE_MS;
}

inline bool infStateFromName(const char *s, InfState &out) {
  static const char *const NAMES[] = {"idle", "running", "paused", "done"};
  for (uint8_t i = 0; i < 4; i++) {
    if (strcmp(s, NAMES[i]) == 0) {
      out = (InfState)i;
      return true;
    }
  }
  return false;
}

inline bool parseUpdatedAt(const char *ob, const char *oe, uint64_t &out) {
  double v;
  if (!jsonInt(ob, oe, "updatedAt", 1, SYNC_MAX_EPOCH_MS, v)) return false;
  out = (uint64_t)v;
  return true;
}

// The body of GET control/<bed>.json. "null" (nothing written yet) is valid and
// empty. False only when the body is not a JSON object at all.
inline bool parseControl(const char *json, size_t len, ControlSnapshot &out) {
  out = ControlSnapshot();
  const char *end = json + len;
  const char *p = jsonWs(json, end);
  if (end - p >= 4 && memcmp(p, "null", 4) == 0) return true;
  if (p >= end || *p != '{' || !jsonSkipValue(p, end)) return false;

  const char *ob, *oe;
  if (jsonSubObject(p, end, "infusion", ob, oe)) {
    RemoteInfusion &r = out.inf;
    r.present = true;
    char state[12];
    double vol, total, done, rev;
    // dosesDone is checked against this object's own total.
    r.valid = jsonString(ob, oe, "state", state, sizeof(state)) && infStateFromName(state, r.state) &&
              jsonInt(ob, oe, "doseVolumeMl", INF_VOL_MIN, INF_VOL_MAX, vol) &&
              jsonInt(ob, oe, "dosesTotal", INF_TOTAL_MIN, INF_TOTAL_MAX, total) &&
              jsonInt(ob, oe, "dosesDone", 0, total, done) && jsonInt(ob, oe, "rev", 0, 4294967295.0, rev) &&
              parseUpdatedAt(ob, oe, r.updatedAt);
    if (r.valid) {
      r.doseVolumeMl = (uint16_t)vol;
      r.dosesTotal = (uint8_t)total;
      r.dosesDone = (uint8_t)done;
      r.rev = (uint32_t)rev;
    }
  }
  if (jsonSubObject(p, end, "cfg", ob, oe)) {
    RemoteCfg &r = out.cfg;
    r.present = true;
    double rx, dev, low, vol;
    r.valid = jsonInt(ob, oe, "rxMlHr", CFG_RX_MIN, CFG_RX_MAX, rx) && jsonInt(ob, oe, "devPct", CFG_DEV_MIN, CFG_DEV_MAX, dev) &&
              jsonInt(ob, oe, "lowPct", CFG_LOW_MIN, CFG_LOW_MAX, low) &&
              jsonInt(ob, oe, "volumeMl", CFG_VOL_MIN, CFG_VOL_MAX, vol) && parseUpdatedAt(ob, oe, r.updatedAt);
    if (r.valid) {
      r.rxMlHr = (uint16_t)rx;
      r.devPct = (uint16_t)dev;
      r.lowPct = (uint16_t)low;
      r.volumeMl = (uint16_t)vol;
    }
  }
  if (jsonSubObject(p, end, "vitalsOn", ob, oe)) {
    out.vitalsOn.present = true;
    out.vitalsOn.valid = jsonBool(ob, oe, "v", out.vitalsOn.v) && parseUpdatedAt(ob, oe, out.vitalsOn.updatedAt);
  }
  if (jsonSubObject(p, end, "test", ob, oe)) {
    RemoteTest &r = out.test;
    r.present = true;
    double n;
    bool kindOk = jsonString(ob, oe, "kind", r.kind, sizeof(r.kind)) && jsonString(ob, oe, "id", r.id, sizeof(r.id));
    bool idOk = kindOk && (strcmp(r.kind, "say") == 0   ? testIdIndex(TEST_SAY_IDS, TEST_SAY_COUNT, r.id) >= 0
                           : strcmp(r.kind, "led") == 0 ? testIdIndex(TEST_LED_IDS, TEST_LED_COUNT, r.id) >= 0
                                                        : false);
    r.valid = idOk && jsonInt(ob, oe, "n", 1, 2147483647.0, n) && parseUpdatedAt(ob, oe, r.updatedAt);
    if (r.valid) r.n = (uint32_t)n;
  }
  return true;
}

// ---------------------------------------------------------------- merge
struct SyncMeta {
  uint64_t updatedAt;   // epoch ms of the last change, 0 = never changed
  uint32_t pendingMs;   // millis() of a change made before NTP
  uint16_t pendingBoot; // boot id of that change
  uint8_t byWeb;        // 1 = the last change came from the website
  uint8_t pending;      // 1 = updatedAt not known yet
};

inline bool remoteIsNewer(uint64_t remoteAt, uint32_t remoteRev, const SyncMeta &local, uint32_t localRev, bool tieByRev) {
  if (local.pending) return false;  // restamped before any poll; device wins until then
  if (remoteAt != local.updatedAt) return remoteAt > local.updatedAt;
  return tieByRev && remoteRev > localRev;
}

// A change on the unit. epochNow = 0 while the clock has not synced.
inline void syncStampLocal(SyncMeta &m, uint64_t epochNow, uint16_t boot, uint32_t nowMs) {
  m.byWeb = 0;
  if (epochNow) {
    m.updatedAt = epochNow;
    m.pending = 0;
  } else {
    m.pending = 1;
    m.pendingBoot = boot;
    m.pendingMs = nowMs;
  }
}

// Once the clock has synced. pendingBootEpoch = epoch ms at the start of the
// boot that made the change (exact or estimated), 0 = unknown. True = changed.
inline bool syncRestamp(SyncMeta &m, uint16_t boot, uint32_t nowMs, uint64_t epochNow, int64_t pendingBootEpoch) {
  if (!m.pending || !epochNow) return false;
  if (m.pendingBoot == boot) m.updatedAt = epochNow - (uint32_t)(nowMs - m.pendingMs);
  else if (pendingBootEpoch > 0) m.updatedAt = (uint64_t)pendingBootEpoch + m.pendingMs;
  else m.updatedAt = epochNow;  // no time base at all: count it as made now
  m.pending = 0;
  return true;
}

inline void syncTakeRemote(SyncMeta &m, uint64_t remoteAt) {
  m.updatedAt = remoteAt;
  m.byWeb = 1;
  m.pending = 0;
}

// A newer web infusion, applied through the same rules as the TFT. "idle" is
// Reset; "done" is never sent by the web (ignored as a state request).
inline void infApplyRemote(Infusion &inf, const RemoteInfusion &r, uint32_t now, uint64_t epochNow) {
  if (r.state == INF_IDLE) inf.reset();
  inf.setField(IF_DOSES_TOTAL, r.dosesTotal, now);  // may clamp the count
  inf.setField(IF_DOSE_ML, r.doseVolumeMl, now);
  if (r.state != INF_IDLE) inf.setField(IF_DOSES_DONE, r.dosesDone, now);
  if (r.state == INF_RUNNING) inf.start(now, epochNow);
  else if (r.state == INF_PAUSED) inf.pause(now);
  inf.rev = r.rev;
}
