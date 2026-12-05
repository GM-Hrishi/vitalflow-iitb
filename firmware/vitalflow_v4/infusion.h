#pragma once
/*
 * Infusion course: timer, dose volume and manual dose count. Pure C++ with no
 * Arduino calls, so tests/infusion_test.cpp can run it on a PC. loop() owns the
 * one instance; infusion_store.h saves it in NVS namespace "vfinf".
 *
 * Rules (docs/CONTRACT.md, beds/<bed>/infusion):
 *   Start    idle|paused -> running. Ignored while done: Reset first.
 *   Pause    running -> paused.
 *   Dose +1  counts one dose (manual only, never automatic). Reaching dosesTotal
 *            sets done and freezes the timer.
 *   Reset    -> idle, elapsed 0, startedAt 0, dosesDone 0. Volume and total stay.
 * Elapsed counts only while running and is the total for the course.
 * Every change bumps rev, the tie-breaker for the website sync.
 *
 * Times: `now` is millis(). `epochNow` is epoch ms, or 0 while the clock has not
 * synced; startedAt is then filled in by clockSynced().
 */
#include <stdint.h>
#include <stdio.h>

const uint16_t INF_VOL_MIN = 1, INF_VOL_MAX = 2000, INF_VOL_DEFAULT = 100;  // the demo bottle is 100 mL
const uint16_t INF_TOTAL_MIN = 1, INF_TOTAL_MAX = 99, INF_TOTAL_DEFAULT = 1;
const uint32_t INF_SAVE_EVERY_MS = 30000;  // checkpoint while running; a reboot loses at most this much

enum InfState : uint8_t { INF_IDLE, INF_RUNNING, INF_PAUSED, INF_DONE };
enum InfField : uint8_t { IF_DOSE_ML, IF_DOSES_DONE, IF_DOSES_TOTAL };

inline const char *infStateName(InfState s) {
  switch (s) {
    case INF_RUNNING: return "running";
    case INF_PAUSED: return "paused";
    case INF_DONE: return "done";
    default: return "idle";
  }
}

struct Infusion {
  InfState state = INF_IDLE;
  uint64_t elapsedMs = 0;    // banked time, without the current run
  uint32_t runStartMs = 0;   // millis() of the current Start, while running
  uint64_t startedAt = 0;    // epoch ms of the first Start of the course; 0 = idle or unknown
  uint32_t firstStartMs = 0; // millis() of that Start, to fill startedAt once the clock syncs
  bool startedAtPending = false;
  uint16_t doseVolumeMl = INF_VOL_DEFAULT;
  uint8_t dosesTotal = INF_TOTAL_DEFAULT;
  uint8_t dosesDone = 0;
  uint32_t rev = 0;
  bool needsStart = false;   // restored paused after a reboot: show "Press Start"

  uint64_t elapsedMsAt(uint32_t now) const {
    return elapsedMs + (state == INF_RUNNING ? (uint32_t)(now - runStartMs) : 0);
  }
  uint32_t elapsedSec(uint32_t now) const { return (uint32_t)(elapsedMsAt(now) / 1000); }

  bool start(uint32_t now, uint64_t epochNow) {
    if (state != INF_IDLE && state != INF_PAUSED) return false;
    if (state == INF_IDLE) {
      startedAt = epochNow;
      startedAtPending = epochNow == 0;
      firstStartMs = now;
    }
    state = INF_RUNNING;
    runStartMs = now;
    needsStart = false;
    rev++;
    return true;
  }

  bool pause(uint32_t now) {
    if (state != INF_RUNNING) return false;
    freeze(now, INF_PAUSED);
    rev++;
    return true;
  }

  // The Start/Pause button.
  bool toggleRun(uint32_t now, uint64_t epochNow) {
    return state == INF_RUNNING ? pause(now) : start(now, epochNow);
  }

  bool doseDone(uint32_t now) {
    if (state == INF_DONE || dosesDone >= dosesTotal) return false;
    dosesDone++;
    settle(now);
    rev++;
    return true;
  }

  bool reset() {
    if (state == INF_IDLE && elapsedMs == 0 && dosesDone == 0 && startedAt == 0 && !startedAtPending) return false;
    state = INF_IDLE;
    elapsedMs = 0;
    startedAt = 0;
    startedAtPending = false;
    dosesDone = 0;
    needsStart = false;
    rev++;
    return true;
  }

  // Rejects values outside the limits and keeps the old one. False = no change.
  bool setField(InfField f, int32_t value, uint32_t now);

  // Call once the clock has synced: a Start made before that gets its real time.
  bool clockSynced(uint32_t now, uint64_t epochNow) {
    if (!startedAtPending || epochNow == 0) return false;
    startedAtPending = false;
    if (state == INF_IDLE) return false;
    startedAt = epochNow - (uint32_t)(now - firstStartMs);
    rev++;
    return true;
  }

  // After a reboot the downtime is unknown: a running course comes back paused.
  void restoreAfterBoot() {
    if (state == INF_RUNNING) state = INF_PAUSED;
    needsStart = state == INF_PAUSED;
    startedAtPending = false;
  }

 private:
  void freeze(uint32_t now, InfState next) {
    elapsedMs = elapsedMsAt(now);
    state = next;
  }

  // Keeps state and dose count consistent after the count or total changed.
  void settle(uint32_t now) {
    if (dosesDone >= dosesTotal && state != INF_DONE) {
      freeze(now, INF_DONE);
      needsStart = false;
    } else if (dosesDone < dosesTotal && state == INF_DONE) {
      // A corrected count reopens the course; the nurse presses Start to go on.
      state = (elapsedMs == 0 && startedAt == 0) ? INF_IDLE : INF_PAUSED;
    }
  }
};

inline void infFieldLimits(InfField f, const Infusion &inf, uint16_t &lo, uint16_t &hi) {
  switch (f) {
    case IF_DOSE_ML: lo = INF_VOL_MIN; hi = INF_VOL_MAX; break;
    case IF_DOSES_DONE: lo = 0; hi = inf.dosesTotal; break;
    default: lo = INF_TOTAL_MIN; hi = INF_TOTAL_MAX; break;
  }
}

inline uint16_t infFieldStep(InfField f) { return f == IF_DOSE_ML ? 10 : 1; }

inline uint16_t infFieldGet(const Infusion &inf, InfField f) {
  switch (f) {
    case IF_DOSE_ML: return inf.doseVolumeMl;
    case IF_DOSES_DONE: return inf.dosesDone;
    default: return inf.dosesTotal;
  }
}

inline bool Infusion::setField(InfField f, int32_t value, uint32_t now) {
  uint16_t lo, hi;
  infFieldLimits(f, *this, lo, hi);
  if (value < lo || value > hi || value == infFieldGet(*this, f)) return false;
  switch (f) {
    case IF_DOSE_ML: doseVolumeMl = (uint16_t)value; break;
    case IF_DOSES_DONE: dosesDone = (uint8_t)value; break;
    default:
      dosesTotal = (uint8_t)value;
      if (dosesDone > dosesTotal) dosesDone = dosesTotal;
      break;
  }
  settle(now);
  rev++;
  return true;
}

// Home footer: "T hh:mm:ss  D n/m".
inline void infFooterText(const Infusion &inf, uint32_t now, char *out, size_t cap) {
  uint32_t s = inf.elapsedSec(now);
  snprintf(out, cap, "T %02lu:%02lu:%02lu  D %u/%u", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
           (unsigned long)(s % 60), inf.dosesDone, inf.dosesTotal);
}

// ---------------------------------------------------------------- NVS record
// Fixed-size record, one NVS blob. A record that fails check is ignored (defaults).
const uint8_t INF_BLOB_VERSION = 1;

struct InfusionBlob {
  uint8_t version;
  uint8_t state;
  uint8_t dosesTotal;
  uint8_t dosesDone;
  uint16_t doseVolumeMl;
  uint16_t reserved;
  uint32_t rev;
  uint32_t reserved2;
  uint64_t elapsedMs;
  uint64_t startedAt;
};

inline InfusionBlob infToBlob(const Infusion &inf, uint32_t now) {
  InfusionBlob b = {};
  b.version = INF_BLOB_VERSION;
  b.state = inf.state;
  b.dosesTotal = inf.dosesTotal;
  b.dosesDone = inf.dosesDone;
  b.doseVolumeMl = inf.doseVolumeMl;
  b.rev = inf.rev;
  b.elapsedMs = inf.elapsedMsAt(now);
  b.startedAt = inf.startedAt;
  return b;
}

// Fills inf and applies restoreAfterBoot(). False = invalid record, inf untouched.
inline bool infFromBlob(const InfusionBlob &b, Infusion &inf) {
  if (b.version != INF_BLOB_VERSION || b.state > INF_DONE) return false;
  if (b.doseVolumeMl < INF_VOL_MIN || b.doseVolumeMl > INF_VOL_MAX) return false;
  if (b.dosesTotal < INF_TOTAL_MIN || b.dosesTotal > INF_TOTAL_MAX || b.dosesDone > b.dosesTotal) return false;
  Infusion r;
  r.state = (InfState)b.state;
  r.dosesTotal = b.dosesTotal;
  r.dosesDone = b.dosesDone;
  r.doseVolumeMl = b.doseVolumeMl;
  r.rev = b.rev;
  r.elapsedMs = b.elapsedMs;
  r.startedAt = b.startedAt;
  r.restoreAfterBoot();
  inf = r;
  return true;
}
