// PC test for bottle_state.h plus the empty-alarm path it protects (rules.h EmptyDetector).
// From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o bottle_state_test bottle_state_test.cpp && ./bottle_state_test
//
// Weight model: one sample every 92 ms (10.9 per second, like serviceLoadCell), gross in grams,
// uniform noise from a fixed-seed LCG, empty set (bottle + tube) 16 g as calEmptyG.
#include <cmath>
#include <cstdio>
#include <functional>

#include "../bottle_state.h"
#include "../rules.h"

static int failures = 0, passes = 0;
static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

static const float CAL_EMPTY_G = 16.0f, DENSITY = 1.005f, PRESENT_G = 10.0f;
static uint32_t rng = 12345;
static float noise(float amp) {
  rng = rng * 1664525u + 1013904223u;
  return ((rng >> 8) & 0xFFFF) / 65535.0f * 2.0f * amp - amp;
}

struct Result {
  bool everEmpty = false, everRemoved = false, everDropped = false, everHung = false;
  bool presentEnd = false, removedEnd = false, emptyEnd = false;
  bool presentAlways = true;     // present was true on every sample
  uint32_t removedAtMs = 0;      // when the removal latched (0 = never)
  uint32_t emptyAtMs = 0;
};

// Runs gross(t_ms) through the same chain as serviceLoadCell(): tracker, then the 3 s empty debounce.
static Result run(float capacityMl, uint32_t durationMs, const std::function<float(uint32_t)> &gross,
                  BottleTracker *tr = nullptr, EmptyDetector *det = nullptr) {
  BottleTracker local;
  EmptyDetector localDet;
  BottleTracker &t = tr ? *tr : local;
  EmptyDetector &d = det ? *det : localDet;
  Result r;
  float band = CAL_EMPTY_G + (float)emptyLimitMl(capacityMl, 5.0, DENSITY);
  for (uint32_t ms = 0; ms < durationMs; ms += 92) {
    float g = gross(ms);
    bool raw = g >= std::fmax(PRESENT_G, 0.5f * CAL_EMPTY_G);
    bool present = t.update(1000 + ms, g, raw, band);
    float fluidMl = std::fmax(0.0f, (g - CAL_EMPTY_G) / DENSITY);
    if (!present) d.reset();
    bool emptyHeld = present && d.update(fluidMl <= emptyLimitMl(capacityMl, 5.0, DENSITY));
    if (emptyHeld && !r.everEmpty) r.emptyAtMs = ms;
    r.everEmpty |= emptyHeld;
    if (t.justRemoved && !r.everRemoved) r.removedAtMs = ms;
    r.everRemoved |= t.justRemoved;
    r.everDropped |= t.justDropped;
    r.everHung |= t.justHung;
    r.presentAlways &= present;
    r.presentEnd = present;
    r.removedEnd = t.removed;
    r.emptyEnd = emptyHeld;
  }
  return r;
}

int main() {
  const float FULL500 = 16 + 520;  // 500 mL bottle with 520 g of fluid
  const float TUBE = 14;            // empty set left on the hook after a removal

  { // 1. steady bottle, fan wander (11 g p-p) and noise: nothing happens in 10 minutes
    Result r = run(500, 600000, [&](uint32_t t) -> float { return FULL500 + 5.5f * std::sin(2 * M_PI * t / 60000.0) + noise(2); });
    check("steady bottle with wander: never removed, never empty, present all along",
          !r.everRemoved && !r.everDropped && !r.everEmpty && r.presentAlways);
  }
  { // 2. real drain at 0.3 g/s (about 1000 mL/h) down to empty: the empty alarm must still fire
    Result r = run(500, 1900000, [&](uint32_t t) -> float {
      return std::fmax(16.0f, FULL500 - 0.3f * t / 1000.0f) + noise(1.5f);
    });
    check("fast drain to empty: no removal, empty alarm fires", !r.everRemoved && !r.everDropped && r.everEmpty && r.presentEnd);
  }
  { // 3. bottle lifted off, empty set stays on the hook (the reported bug)
    Result r = run(500, 120000, [&](uint32_t t) -> float { return t < 20000 ? FULL500 + noise(2) : TUBE + noise(1); });
    check("removal with the tube left on the hook: latched", r.everRemoved && r.removedEnd);
    check("  ... within 2 s of the lift", r.removedAtMs >= 20000 && r.removedAtMs <= 22000);
    check("  ... never reads as empty, ends with no bottle", !r.everEmpty && !r.presentEnd);
  }
  { // 4. same, but the median filter spreads the drop over 0.5 s and the hook rings
    Result r = run(500, 180000, [&](uint32_t t) -> float {
      if (t < 20000) return FULL500 + noise(2);
      float s = (t - 20000) / 1000.0f;
      float ramp = s < 0.5f ? FULL500 + (TUBE - FULL500) * (s / 0.5f) : TUBE;
      float ring = s > 0.5f ? 25.0f * std::exp(-(s - 0.5f) / 0.8f) * std::sin(2 * M_PI * 2.0 * (s - 0.5f)) : 0;
      return ramp + ring + noise(1.5f);
    });
    check("removal with ringing: latched, never empty, no false re-hang for 160 s",
          r.everRemoved && !r.everEmpty && !r.everHung && !r.presentEnd);
  }
  { // 5. removal then slow creep (+4 g over 2 min) and swinging hook (6 g p-p): still no bottle
    Result r = run(500, 240000, [&](uint32_t t) -> float {
      if (t < 20000) return FULL500 + noise(2);
      float s = (t - 20000) / 1000.0f;
      return TUBE + std::fmin(4.0f, 4.0f * s / 120.0f) + 3.0f * std::sin(2 * M_PI * s / 5.0) + noise(1);
    });
    check("creep and swing after removal never count as a bottle", r.everRemoved && !r.everHung && !r.everEmpty && !r.presentEnd);
  }
  { // 6. removal to the bare hook (under the presence threshold)
    Result r = run(500, 60000, [&](uint32_t t) -> float { return t < 20000 ? FULL500 + noise(2) : 3.0f + noise(1); });
    check("removal to the bare hook: no bottle, never empty", !r.everEmpty && !r.presentEnd);
  }
  { // 7. the same bottle hung again after 30 s
    Result r = run(500, 120000, [&](uint32_t t) -> float {
      if (t < 20000) return FULL500 + noise(2);
      if (t < 50000) return TUBE + noise(1);
      return FULL500 + noise(2);
    });
    check("rehang: removal then hung again, present at the end, never empty", r.everRemoved && r.everHung && r.presentEnd && !r.everEmpty);
  }
  { // 8. bump: weight 40 g low for 1 s, then back
    Result r = run(500, 60000, [&](uint32_t t) -> float { return (t >= 20000 && t < 21000 ? FULL500 - 40 : FULL500) + noise(2); });
    check("1 s bump: ignored", !r.everRemoved && !r.everDropped && r.presentAlways && !r.everEmpty);
  }
  { // 9. bottle held low for 3 s by a hand (40 g less, still well above the empty band), then released
    Result r = run(500, 60000, [&](uint32_t t) -> float { return (t >= 20000 && t < 23000 ? FULL500 - 40 : FULL500) + noise(2); });
    check("3 s hold: not a removal, present all along, never empty", !r.everRemoved && r.presentAlways && !r.everEmpty);
    check("  ... flow history reset requested (justDropped)", r.everDropped);
  }
  { // 10. quick swap to a lighter 100 mL bottle (136 g) without ever dropping to the tube
    Result r = run(500, 60000, [&](uint32_t t) -> float { return (t < 20000 ? FULL500 : 136.0f) + noise(2); });
    check("quick swap to a lighter bottle: not removed, present, flow reset requested",
          !r.everRemoved && r.presentAlways && r.everDropped && !r.everEmpty);
  }
  { // 11. empty set on the hook, then a nearly empty bottle (30 g gross) is hung: real empty, must alarm
    Result r = run(500, 120000, [&](uint32_t t) -> float {
      if (t < 20000) return FULL500 + noise(2);
      if (t < 50000) return TUBE + noise(1);
      return 30.0f + noise(1);
    });
    check("nearly empty bottle hung after a removal: bottle seen again, then the empty alarm fires",
          r.everRemoved && r.everHung && r.presentEnd && r.everEmpty);
  }
  { // 12. 100 mL bottle (capacity 100): removal from full
    Result r = run(100, 120000, [&](uint32_t t) -> float { return t < 20000 ? 16 + 100.5f + noise(1) : TUBE + noise(1); });
    check("100 mL bottle removal: latched, never empty", r.everRemoved && !r.everEmpty && !r.presentEnd);
  }
  { // 13. power-on: bare hook, then a bottle is hung (0.5 s ramp)
    Result r = run(500, 60000, [&](uint32_t t) -> float {
      if (t < 10000) return 2.0f + noise(1);
      float s = (t - 10000) / 1000.0f;
      return (s < 0.5f ? 2.0f + (FULL500 - 2.0f) * s / 0.5f : FULL500) + noise(2);
    });
    check("hanging a bottle at power-on: present, no removal, no drop, never empty",
          r.presentEnd && !r.everRemoved && !r.everDropped && !r.everEmpty);
  }
  { // 14. empty bottle left hanging after a normal drain, then taken off (drop is only the bottle's own weight)
    Result r = run(500, 120000, [&](uint32_t t) -> float { return t < 60000 ? 16.0f + noise(1) : 3.0f + noise(1); });
    check("empty bottle: alarm fires, then no bottle once taken off", r.everEmpty && !r.presentEnd);
  }
  { // 15. reset(): a load cell fault clears the latch
    BottleTracker tr;
    run(500, 30000, [&](uint32_t t) -> float { return t < 10000 ? FULL500 : TUBE; }, &tr);
    check("tracker latched before the reset", tr.removed);
    tr.reset();
    check("reset() clears the latch", !tr.removed && std::isnan(tr.ref));
  }
  std::printf("%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
