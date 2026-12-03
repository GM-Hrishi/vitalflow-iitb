#pragma once
/*
 * Flow from the weight trend (least-squares regression over adaptive windows).
 * MOVED, not rewritten, from vitalflow_v4.ino in Phase 6 so that
 * tests/flow_events_test.cpp can run the real estimator on simulated weight:
 * the globals became members, millis() became the `now` argument, and the
 * Arduino constrain() is spelled out. Every arithmetic line is unchanged.
 * This estimator feeds the FLOW STOPPED / FLOW ABOVE / FLOW BELOW alarms.
 *
 * The sketch keeps the 1 Hz sampling, the settle time after hanging, and the
 * reset on a removed or swapped bottle (serviceLoadCell()).
 */
#include <stdint.h>
#include <math.h>

const uint16_t FLOW_WINDOW_S = 300;          // regression window: 5 min so ward-speed drips (~60 mL/hr) register
const uint16_t FLOW_MIN_POINTS = 10;         // need 10 s of data before reporting flow
const float FLOW_MIN_DROP_G = 1.5f;          // smallest drop counted as flow in any window
const uint32_t FLOW_HOLD_MS = 30000;         // keep the last real rate this long while still draining

struct FlowEstimator {
  float flowT[FLOW_WINDOW_S];   // seconds since flowT0
  float flowW[FLOW_WINDOW_S];   // fluid grams
  uint16_t flowCount = 0, flowPos = 0;
  uint32_t flowT0 = 0;
  // The held rate. These were function statics in adaptiveFlowMlPerHr(), so
  // clear() (resetFlow()) never reset them; it still does not.
  float lastFlow = 0;
  uint32_t lastFlowMs = 0;

  void clear(uint32_t now) {
    flowCount = 0;
    flowPos = 0;
    flowT0 = now;
  }

  // One point per second: fluid grams now.
  void add(uint32_t now, float fluidG) {
    flowT[flowPos] = (now - flowT0) / 1000.0f;
    flowW[flowPos] = fluidG;
    flowPos = (flowPos + 1) % FLOW_WINDOW_S;
    if (flowCount < FLOW_WINDOW_S) flowCount++;
  }

  // Least-squares slope of fluid grams vs time over the window, in g/s.
  // Least-squares slope (g/s) and its standard error over the newest k points.
  bool slopeOver(uint16_t k, float &slope, float &se) {
    if (k < 5 || k > flowCount) return false;
    float st = 0, sw = 0;
    for (uint16_t i = 0; i < k; i++) {
      uint16_t j = (flowPos + FLOW_WINDOW_S - k + i) % FLOW_WINDOW_S;
      st += flowT[j];
      sw += flowW[j];
    }
    float mt = st / k, mw = sw / k, stt = 0, stw = 0;
    for (uint16_t i = 0; i < k; i++) {
      uint16_t j = (flowPos + FLOW_WINDOW_S - k + i) % FLOW_WINDOW_S;
      stt += (flowT[j] - mt) * (flowT[j] - mt);
      stw += (flowT[j] - mt) * (flowW[j] - mw);
    }
    if (stt <= 0) return false;
    slope = stw / stt;
    float ss = 0;
    for (uint16_t i = 0; i < k; i++) {
      uint16_t j = (flowPos + FLOW_WINDOW_S - k + i) % FLOW_WINDOW_S;
      float r = flowW[j] - (mw + slope * (flowT[j] - mt));
      ss += r * r;
    }
    se = sqrtf(ss / (k - 2) / stt);
    return true;
  }

  // Flow from the weight trend, as fast as the scale allows: the shortest window
  // (10 s .. 120 s) whose drop is clearly real (slope > 3 standard errors and
  // at least FLOW_MIN_DROP_G) wins. Fast draining shows in ~10 s; slow drips
  // need the longer windows to rise above the scale noise.
  float adaptiveFlowMlPerHr(uint32_t now, float densityGPerMl) {
    static const uint16_t WINDOWS[] = {10, 20, 40, 80, 160, 300};
    float longest = 0;  // slope over the longest window available, g/s
    for (uint16_t k : WINDOWS) {
      float slope, se;
      if (!slopeOver(k, slope, se)) break;
      longest = slope;
      if (-slope > 3.0f * se && -slope * (k - 1) >= FLOW_MIN_DROP_G) {
        float v = -slope * 3600.0f / densityGPerMl;
        lastFlow = v < 0.0f ? 0.0f : (v > 6000.0f ? 6000.0f : v);  // up to 100 mL/min
        lastFlowMs = now;
        return lastFlow;
      }
    }
    // A slow drip can dip under the noise test for a few seconds; while the
    // bottle is still getting lighter, keep the last real rate instead of
    // flickering to 0. A true stop fails this within FLOW_HOLD_MS.
    if (lastFlowMs && now - lastFlowMs < FLOW_HOLD_MS && longest < 0) return lastFlow;
    return 0;
  }

  // Not called anywhere (it was unused in the sketch too); kept as it was.
  float flowSlope() {
    float n = flowCount, st = 0, sw = 0, stt = 0, stw = 0;
    for (uint16_t i = 0; i < flowCount; i++) {
      st += flowT[i];
      sw += flowW[i];
      stt += flowT[i] * flowT[i];
      stw += flowT[i] * flowW[i];
    }
    float den = n * stt - st * st;
    if (den <= 0) return 0;
    return (n * stw - st * sw) / den;
  }
};
