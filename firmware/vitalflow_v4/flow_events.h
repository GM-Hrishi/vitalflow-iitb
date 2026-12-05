#pragma once
/*
 * Unusual flow events (docs/CONTRACT.md, events/<bed>). Pure C++ with no Arduino
 * calls, so tests/flow_events_test.cpp can run it on a PC. loop() feeds it about
 * once a second; it never changes an alarm in rules.h (those run unchanged).
 *
 *   fast / slow  flow outside Rx +/- devPct for 60 s (needs an order, Rx > 0)
 *   stalled      infusion running, bottle present and not empty, and the
 *                regression flow estimate (flow_estimate.h) at or below the
 *                flow-stopped threshold for the hold time (owner amendment 1:
 *                no raw "grams in 3 min" test, because the HX711 wanders up to
 *                11 g peak-to-peak in 60 s)
 *   jump         weight changes by more than 20 g within 2 s with the bottle on
 *                the hook. Never on a bottle change (amendment 2): hanging,
 *                lifting, removing or swapping a bottle disarms it until the
 *                bottle has been stable for 10 s, and a step up that stays up is
 *                a new bottle hung over the old one, not an event.
 *
 * One event per episode; the condition must clear before the same type fires again.
 */
#include <stdint.h>
#include "rules.h"

// Thresholds. All of them: TUNE on rig.
const uint32_t FE_BAND_HOLD_MS = 60000;     // TUNE on rig: fast/slow must last this long
const uint32_t FE_STALL_HOLD_MS = 180000;   // TUNE on rig: stalled must last this long
const uint32_t FE_STALL_CLEAR_MS = 30000;   // TUNE on rig: flow must be back this long to end a stall episode
const float FE_JUMP_G = 20.0f;              // TUNE on rig: weight change counted as a jump
const uint32_t FE_JUMP_WINDOW_MS = 2000;    // TUNE on rig: ... within this time
const uint32_t FE_JUMP_DECIDE_MS = 3000;    // TUNE on rig: wait this long to tell a bump from a new bottle
const float FE_SWAP_UP_G = 15.0f;           // TUNE on rig: a step up this big that stays = new bottle (sketch: BOTTLE_SWAP_JUMP_G)
const uint32_t FE_REARM_STABLE_MS = 10000;  // TUNE on rig: bottle stable this long before jumps count again

enum FlowEventType : uint8_t { FE_FAST, FE_SLOW, FE_STALLED, FE_JUMP, FE_TYPE_COUNT };

inline const char *flowEventName(uint8_t t) {
  switch (t) {
    case FE_FAST: return "fast";
    case FE_SLOW: return "slow";
    case FE_STALLED: return "stalled";
    case FE_JUMP: return "jump";
    default: return "?";
  }
}

// +1 above the band, -1 below it, 0 inside it or not judged. The same ratio as
// ALARM_FLOW_HIGH / ALARM_FLOW_LOW in evaluate() (rules.h), copied here because
// rules.h stays byte-identical: keep the two in step.
inline int8_t flowBand(double flowMlHr, uint16_t rxMlHr, uint16_t devPct) {
  if (flowMlHr <= RULE_FLOW_STOPPED_ML_PER_HR || rxMlHr == 0) return 0;
  const double ratio = flowMlHr / (double)rxMlHr;
  const double band = (double)devPct / 100.0;
  if (ratio > 1 + band) return 1;
  if (ratio < 1 - band) return -1;
  return 0;
}

struct FlowInput {
  uint32_t nowMs;
  float grossG;      // bottle + fluid on the hook
  float flowMlHr;    // the regression estimate (g.flowMlPerHr)
  bool hxOk;         // load cell connected and tared
  bool present;      // a bottle is on the hook
  bool empty;        // bottle-empty detector
  bool running;      // infusion state == running
  uint16_t rxMlHr;   // the order, 0 = none
  uint16_t devPct;
};

struct FlowEvent {
  uint8_t type;
  uint32_t startMs;       // millis() when the condition started
  uint16_t durationS;     // how long it had lasted when raised
  float peakFlow;         // fast: highest, slow: lowest, else the flow at the time
  uint16_t expectedFlow;  // the order at the time, 0 = none
};

struct FlowEventDetector {
  // fast / slow
  int8_t bandDir = 0;
  uint32_t bandSince = 0;
  float bandPeak = 0;
  bool bandFired = false;
  // stalled
  bool stallOn = false, stallFired = false;
  uint32_t stallSince = 0, flowBackSince = 0;
  // jump: the last few 1 Hz weights
  static const uint8_t JN = 4;
  float jw[JN];
  uint32_t jt[JN];
  uint8_t jn = 0;
  bool wasPresent = false, jumpPending = false;
  uint32_t stableSince = 0, jumpAt = 0;
  float jumpBase = 0;

  // About once a second. True when an event is raised (at most one per call).
  bool update(const FlowInput &in, FlowEvent &ev) {
    const uint32_t now = in.nowMs;
    bool fired = false;

    // ---- fast / slow
    int8_t dir = (in.hxOk && in.present && !in.empty) ? flowBand(in.flowMlHr, in.rxMlHr, in.devPct) : 0;
    if (dir != bandDir) {
      bandDir = dir;
      bandSince = now;
      bandPeak = in.flowMlHr;
      bandFired = false;
    } else if (dir != 0) {
      if ((dir > 0 && in.flowMlHr > bandPeak) || (dir < 0 && in.flowMlHr < bandPeak)) bandPeak = in.flowMlHr;
      if (!bandFired && now - bandSince >= FE_BAND_HOLD_MS) {
        bandFired = true;
        ev = {(uint8_t)(dir > 0 ? FE_FAST : FE_SLOW), bandSince, (uint16_t)((now - bandSince) / 1000), bandPeak,
              in.rxMlHr};
        fired = true;
      }
    }

    // ---- stalled
    // Paused, no bottle or an empty one ends an episode at once. A flow reading
    // ends it only once it has lasted FE_STALL_CLEAR_MS: near a stop the estimate
    // blips above the threshold on noise, which must not start a new episode.
    bool watch = in.hxOk && in.running && in.present && !in.empty;
    bool stopped = in.flowMlHr <= RULE_FLOW_STOPPED_ML_PER_HR;
    if (stopped) flowBackSince = 0;
    else if (!flowBackSince) flowBackSince = now;
    bool flowBack = !stopped && now - flowBackSince >= FE_STALL_CLEAR_MS;
    if (!watch || flowBack || (!stallOn && !stopped)) {
      stallOn = stallFired = false;
    } else if (!stallOn) {
      stallOn = true;
      stallSince = now;
    } else if (!stallFired && now - stallSince >= FE_STALL_HOLD_MS && !fired) {
      stallFired = true;
      ev = {FE_STALLED, stallSince, (uint16_t)((now - stallSince) / 1000), in.flowMlHr, in.rxMlHr};
      fired = true;
    }

    // ---- jump
    if (!in.hxOk || !in.present) {
      wasPresent = jumpPending = false;
      jn = 0;
      return fired;
    }
    if (!wasPresent) {  // just hung: wait until it is stable
      wasPresent = true;
      stableSince = now;
      jn = 0;
    }
    if (jn == JN) {
      for (uint8_t i = 1; i < JN; i++) {
        jw[i - 1] = jw[i];
        jt[i - 1] = jt[i];
      }
      jn--;
    }
    jw[jn] = in.grossG;
    jt[jn] = now;
    jn++;

    if (jumpPending) {
      // Decide after FE_JUMP_DECIDE_MS, on a call where nothing else fired.
      if (now - jumpAt < FE_JUMP_DECIDE_MS || fired) return fired;
      jumpPending = false;
      stableSince = now;  // disarmed again for FE_REARM_STABLE_MS either way
      if (in.grossG - jumpBase >= FE_SWAP_UP_G) return false;  // stayed up: a new bottle over the old one
      ev = {FE_JUMP, jumpAt, (uint16_t)((now - jumpAt) / 1000), in.flowMlHr, in.rxMlHr};
      return true;
    }

    // Largest change against any sample in the last FE_JUMP_WINDOW_MS.
    float delta = 0, base = in.grossG;
    for (uint8_t i = 0; i + 1 < jn; i++) {
      if (now - jt[i] > FE_JUMP_WINDOW_MS) continue;
      float d = in.grossG - jw[i];
      if (d < 0) d = -d;
      if (d > delta) {
        delta = d;
        base = jw[i];
      }
    }
    if (delta > FE_JUMP_G) {
      if (now - stableSince >= FE_REARM_STABLE_MS) {
        jumpPending = true;
        jumpAt = now;
        jumpBase = base;
      }
      stableSince = now;
    }
    return fired;
  }
};
