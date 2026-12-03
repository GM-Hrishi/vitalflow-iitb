// PC test for flow_events.h, and for the stalled rule run through the real
// regression estimator (flow_estimate.h). From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o flow_events_test flow_events_test.cpp && ./flow_events_test
//
// Weight model for the simulated runs (1 sample per second, like serviceLoadCell):
//   gross = 16 g bottle + fluid0 - rate * t + wander + noise
//   wander = 5.5 g * sin(2 pi t / 60 s): 11 g peak-to-peak over 60 s, the worst
//            HX711 wander measured (DRIPTRACE_FACTS.md); "noise only" runs use 0
//   noise  = uniform +/-1 g from a fixed-seed LCG (measured noise 0.6-1.3 g)
#include <cmath>
#include <cstdio>

#include "../flow_estimate.h"
#include "../flow_events.h"

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

static FlowInput base(uint32_t now) {
  FlowInput in = {};
  in.nowMs = now;
  in.grossG = 100;
  in.flowMlHr = 100;
  in.hxOk = in.present = in.running = true;
  in.empty = false;
  in.rxMlHr = 100;
  in.devPct = 30;
  return in;
}

// Feeds `secs` 1 Hz samples of a constant input; returns the number of events
// and the last one.
struct Run {
  FlowEventDetector d;
  uint32_t now = 1000;
  int events = 0;
  FlowEvent last = {};
  int count[FE_TYPE_COUNT] = {};
  void feed(FlowInput in, int secs) {
    for (int i = 0; i < secs; i++, now += 1000) {
      in.nowMs = now;
      FlowEvent ev;
      if (d.update(in, ev)) {
        events++;
        last = ev;
        count[ev.type]++;
      }
    }
  }
};

// ---------------------------------------------------------------- simulation
struct Lcg {
  uint32_t s = 12345;
  float uniform() {  // -1 .. 1
    s = s * 1664525u + 1013904223u;
    return (s >> 8) / 8388608.0f - 1.0f;
  }
};

const float EMPTY_BOTTLE_G = 16.0f, DENSITY = 1.005f;

// The 1 Hz part of serviceLoadCell(): settle, swap reset, estimator.
struct Rig {
  FlowEstimator est;
  FlowEventDetector det;
  Lcg rng;
  uint32_t now = 1000;
  uint32_t settleUntil = 0;
  float lastGross = NAN;
  float flow = 0;
  int stalls = 0, events = 0;
  uint32_t firstStallAt = 0, firstFlowAt = 0;

  void reset() {
    est.clear(now);
    lastGross = NAN;
    settleUntil = now + 10000;  // BOTTLE_SETTLE_MS
  }
  // One second. fluidG = true fluid on the hook; wander/noise added here.
  void step(float fluidG, bool wander, bool running, uint16_t rx, float t) {
    float gross = EMPTY_BOTTLE_G + fluidG + (wander ? 5.5f * sinf(2.0f * 3.14159265f * t / 60.0f) : 0.0f) + rng.uniform();
    bool present = gross >= 10.0f;
    if (!present || (!std::isnan(lastGross) && gross - lastGross > 15.0f)) reset();
    lastGross = gross;
    if (present && (int32_t)(now - settleUntil) >= 0) est.add(now, gross - EMPTY_BOTTLE_G);
    flow = est.flowCount >= FLOW_MIN_POINTS ? est.adaptiveFlowMlPerHr(now, DENSITY) : 0;
    if (flow > 0 && !firstFlowAt) firstFlowAt = now;
    FlowInput in = {now, gross, flow, true, present, false, running, rx, 30};
    FlowEvent ev;
    if (det.update(in, ev)) {
      events++;
      if (ev.type == FE_STALLED) {
        stalls++;
        if (!firstStallAt) firstStallAt = now;
      }
    }
    now += 1000;
  }
};

// Hangs a bottle and drips at rateMlHr for secs; then (optionally) stops.
static Rig simulate(float fluid0Ml, float rateMlHr, int secs, bool wander, float stopAfterS = -1, int extraS = 0) {
  Rig r;
  r.reset();
  float fluidG = fluid0Ml * DENSITY;
  for (int s = 0; s < secs + extraS; s++) {
    bool flowing = stopAfterS < 0 || s < stopAfterS;
    if (flowing) fluidG -= rateMlHr * DENSITY / 3600.0f;
    r.step(fluidG, wander, true, 0, (float)s);
  }
  return r;
}

int main() {
  // ---- fast / slow
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 150;
    r.feed(in, 60);
    check("fast: not before 60 s", r.events == 0);
    in.flowMlHr = 170;
    r.feed(in, 1);
    check("fast: raised at 60 s with the peak and the order",
          r.events == 1 && r.last.type == FE_FAST && r.last.durationS == 60 && r.last.peakFlow == 170 && r.last.expectedFlow == 100);
    r.feed(in, 300);
    check("fast: once per episode", r.events == 1);
    in.flowMlHr = 100;
    r.feed(in, 5);
    in.flowMlHr = 50;
    r.feed(in, 30);
    in.flowMlHr = 40;
    r.feed(in, 31);
    check("slow: raised after 60 s with the lowest flow", r.events == 2 && r.last.type == FE_SLOW && r.last.peakFlow == 40);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 130;  // ratio exactly 1.3: inside, as in rules.h
    r.feed(in, 200);
    in.flowMlHr = 70;   // exactly 0.7: inside
    r.feed(in, 200);
    check("band edges (+/-30% exactly) are inside, as in rules.h", r.events == 0);
    in.flowMlHr = 131;
    r.feed(in, 61);
    check("just outside the band fires", r.events == 1 && r.last.type == FE_FAST);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 150;
    r.feed(in, 40);
    in.flowMlHr = 100;
    r.feed(in, 1);
    in.flowMlHr = 150;
    r.feed(in, 40);
    check("an interruption restarts the 60 s", r.events == 0);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.rxMlHr = 0;
    in.flowMlHr = 999;
    r.feed(in, 120);
    check("no order (Rx 0): no fast/slow", r.events == 0);
    in.rxMlHr = 100;
    in.flowMlHr = 1;  // stopped flow is not "slow" (the stalled rule covers it)
    in.running = false;
    r.feed(in, 120);
    in.flowMlHr = 999;
    in.empty = true;
    r.feed(in, 120);
    in.empty = false;
    in.present = false;
    r.feed(in, 120);
    check("stopped flow, empty or no bottle: no fast/slow", r.events == 0);
  }
  check("flowBand matches the rules.h ratio",
        flowBand(131, 100, 30) == 1 && flowBand(130, 100, 30) == 0 && flowBand(69, 100, 30) == -1 &&
            flowBand(70, 100, 30) == 0 && flowBand(1, 100, 30) == 0 && flowBand(1.01, 100, 30) == -1 && flowBand(500, 0, 30) == 0);

  // ---- stalled, direct input
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 0;
    r.feed(in, 180);
    check("stalled: not before the hold time", r.events == 0);
    r.feed(in, 1);
    check("stalled: raised at 180 s", r.events == 1 && r.last.type == FE_STALLED && r.last.durationS == 180);
    r.feed(in, 600);
    check("stalled: once per episode", r.events == 1);
    in.flowMlHr = 1.0f;  // at the threshold still counts as stopped
    r.feed(in, 1);
    in.flowMlHr = 1.1f;
    r.feed(in, 29);      // a flow blip under 30 s does not end the episode
    in.flowMlHr = 1.0f;
    r.feed(in, 400);
    check("a flow reading under 30 s does not start a new episode; exactly 1 mL/hr counts as stopped", r.events == 1);
    in.flowMlHr = 1.1f;
    r.feed(in, 31);      // flow back for 30 s (31 samples at 1 Hz) ends it
    in.flowMlHr = 0;
    r.feed(in, 181);
    check("flow back for 30 s re-arms it", r.events == 2);
    in.running = false;
    r.feed(in, 1);
    in.running = true;
    r.feed(in, 181);
    check("a pause ends the episode at once", r.events == 3);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 0;
    in.running = false;
    r.feed(in, 400);
    in.running = true;
    in.empty = true;
    r.feed(in, 400);
    in.empty = false;
    in.present = false;
    r.feed(in, 400);
    in.present = true;
    in.hxOk = false;
    r.feed(in, 400);
    check("stalled needs running, bottle present, not empty, load cell ok", r.events == 0);
  }

  // ---- jump
  {
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 100;
    r.feed(in, 15);  // hung and stable
    in.grossG = 125;
    r.feed(in, 1);   // bump on the line
    in.grossG = 100;
    r.feed(in, 2);
    check("jump: decided only after 3 s", r.events == 0);
    r.feed(in, 1);
    check("bump with the bottle present -> jump", r.events == 1 && r.last.type == FE_JUMP);
    in.grossG = 70;
    r.feed(in, 1);
    in.grossG = 100;
    r.feed(in, 5);
    check("a second bump inside the 10 s re-arm time is ignored", r.events == 1);
    r.feed(in, 10);
    in.grossG = 75;
    r.feed(in, 1);
    in.grossG = 100;
    r.feed(in, 4);
    check("after 10 s stable a downward bump fires again", r.events == 2 && r.last.type == FE_JUMP);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.grossG = 36;  // nearly empty old bottle
    r.feed(in, 20);
    in.grossG = 132;  // new full bottle hung over it within one sample, never absent
    r.feed(in, 30);
    check("fast swap with the bottle present throughout -> no jump", r.count[FE_JUMP] == 0);
  }
  {
    Run r;
    FlowInput in = base(0);
    in.grossG = 36;
    r.feed(in, 20);
    in.grossG = 60;  // hand lifting it: still over 10 g for a moment
    r.feed(in, 1);
    in.present = false;
    in.grossG = 2;
    r.feed(in, 8);
    in.present = true;
    in.grossG = 132;
    r.feed(in, 2);
    in.grossG = 128;  // settling after hanging
    r.feed(in, 3);
    in.grossG = 131;
    r.feed(in, 30);
    check("removing and hanging a bottle -> no jump", r.count[FE_JUMP] == 0);
    in.grossG = 106;
    r.feed(in, 1);
    in.grossG = 131;
    r.feed(in, 4);
    check("...and jumps count again once it has been stable 10 s", r.count[FE_JUMP] == 1);
  }
  {
    Run r;
    FlowInput in = base(0);
    r.feed(in, 15);
    in.grossG = 120;  // 20 g exactly is not "more than 20 g"
    r.feed(in, 1);
    in.grossG = 100;
    r.feed(in, 5);
    check("exactly 20 g is not a jump", r.events == 0);
  }
  {
    Run r;
    FlowInput in = base(0);
    for (int s = 0; s < 600; s++) {
      in.grossG = 100 + 5.5f * std::sin(2 * 3.14159265 * s / 60.0);
      r.feed(in, 1);
    }
    check("11 g p-p wander over 60 s is not a jump", r.events == 0);
  }
  {
    // A jump and a fast event due on the same call: neither is lost.
    Run r;
    FlowInput in = base(0);
    in.flowMlHr = 150;
    r.feed(in, 57);
    in.grossG = 125;
    r.feed(in, 1);
    in.grossG = 100;
    r.feed(in, 10);
    check("two events due together are both raised", r.count[FE_FAST] == 1 && r.count[FE_JUMP] == 1);
  }

  // ---- stalled through the real estimator (owner amendment 1)
  {
    Rig demo = simulate(500, 300, 20 * 60, true);
    check("demo rate 300 mL/hr + 11 g p-p wander, 20 min: no stall", demo.stalls == 0);
    Rig ward = simulate(500, 60, 20 * 60, true);
    check("ward rate 60 mL/hr + 11 g p-p wander, 20 min: no stall", ward.stalls == 0);
    Rig wardQuiet = simulate(500, 60, 20 * 60, false);
    std::printf("      ward rate, noise only: first flow reading %lu s after hanging\n",
                (unsigned long)((wardQuiet.firstFlowAt - 1000) / 1000));
    check("ward rate 60 mL/hr, noise only, from hanging: no stall", wardQuiet.stalls == 0);
    Rig slow = simulate(500, 40, 20 * 60, false);
    // Reported, not asserted: at 40 mL/hr (0.67 g/min) the estimate comes and goes.
    std::printf("INFO  40 mL/hr, noise only, 20 min: %d stall event(s)%s\n", slow.stalls,
                slow.stalls ? " (the estimator cannot hold a reading this slow)" : "");
  }
  {
    // 300 mL/hr for 5 min, then the drip stops; noise only.
    Rig r = simulate(500, 300, 300, false, 300, 15 * 60);
    uint32_t stopAt = 1000 + 300 * 1000;
    uint32_t after = r.firstStallAt ? (r.firstStallAt - stopAt) / 1000 : 0;
    std::printf("      real stop, noise only: stalled %lu s after the stop; %d stall event(s), %d event(s) in all\n",
                (unsigned long)after, r.stalls, r.events);
    // The estimate lags a stop: its 160 s and 300 s windows still hold the earlier
    // draining and keep reporting a shrinking flow until they are mostly flat.
    // So the bound is the hold time plus the longest window (FLOW_WINDOW_S).
    check("real stop (noise only) -> stalled within hold time + estimator window",
          r.stalls == 1 && after <= FE_STALL_HOLD_MS / 1000 + FLOW_WINDOW_S);
  }
  {
    Rig r = simulate(500, 300, 300, true, 300, 15 * 60);
    uint32_t stopAt = 1000 + 300 * 1000;
    // Reported, not asserted: short windows read downward wander as flow, which
    // keeps the estimate above 1 mL/hr. The FLOW STOPPED alarm shares this limit.
    if (r.stalls)
      std::printf("INFO  real stop + 11 g p-p wander: stalled %lu s after the stop\n",
                  (unsigned long)((r.firstStallAt - stopAt) / 1000));
    else
      std::printf("INFO  real stop + 11 g p-p wander: NOT detected in 15 min (wander reads as flow)\n");
  }

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
