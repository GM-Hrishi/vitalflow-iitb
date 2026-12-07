// PC test for voice_repeat.h. From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o voice_repeat_test voice_repeat_test.cpp && ./voice_repeat_test
#include <cstdio>
#include <vector>

#include "../voice_repeat.h"

static int failures = 0, passes = 0;
static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

// Steps the repeater every 100 ms from t0 to t1 with a fixed wanted phrase; returns the times it spoke.
static std::vector<uint32_t> run(VoiceRepeater &r, uint32_t t0, uint32_t t1, uint8_t want) {
  std::vector<uint32_t> at;
  for (uint32_t t = t0; t <= t1; t += 100)
    if (r.update(t, want) != SAY_NONE) at.push_back(t);
  return at;
}

int main() {
  // every banner text drawBanner() can be given
  struct Row { const char *text; uint8_t say; };
  const Row rows[] = {
      {"CHECK PATIENT NOW", SAY_UNRESPONSIVE},   {"LOAD CELL OFFLINE", SAY_NONE},
      {"TARING - HOOK EMPTY", SAY_NONE},         {"HANG IV BOTTLE", SAY_NO_BOTTLE},
      {"BOTTLE EMPTY", SAY_BAG_EMPTY},           {"LOW HEART RATE", SAY_HR_LOW},
      {"VITALS ALERT", SAY_SPO2_LOW},            {"FLOW STOPPED", SAY_FLOW_STOPPED},
      {"PATIENT STRESSED", SAY_HR_HIGH},         {"IRREGULAR HEARTBEAT", SAY_IRREGULAR},
      {"HR OUTSIDE PATIENT RANGE", SAY_IRREGULAR}, {"Unusual flow: fast", SAY_FLOW_FAST},
      {"Unusual flow: slow", SAY_FLOW_SLOW},     {"Unusual flow: stalled", SAY_FLOW_STOPPED},
      {"Unusual flow: jump", SAY_BAG_DISTURBED}, {"Unusual flow: ?", SAY_NONE},
      {"FLOW ABOVE ORDER", SAY_FLOW_FAST},       {"FLOW BELOW ORDER", SAY_FLOW_SLOW},
      {"LOW VOLUME", SAY_FLUID_LOW},             {"PULSE-OX OFFLINE", SAY_NONE},
      {"NO WIFI - AP 192.168.4.1", SAY_NONE},    {"STATUS: OK", SAY_NONE},
  };
  bool all = true;
  for (const Row &r : rows) {
    bool ok = sayForBanner(r.text) == r.say;
    if (!ok) std::printf("      \"%s\": got %u, want %u\n", r.text, sayForBanner(r.text), r.say);
    all &= ok;
  }
  check("all 22 banner texts map to the right phrase (or silence)", all);

  {
    VoiceRepeater r;
    auto at = run(r, 0, 60000, SAY_NO_BOTTLE);
    check("no bottle: spoken at once, then every 5 s, 13 times in 60 s", at.size() == 13 && at[0] == 0 && at[1] == 5000 && at[12] == 60000);
  }
  {
    VoiceRepeater r;
    auto at = run(r, 7000, 31000, SAY_BAG_EMPTY);
    check("starts at the moment the banner appears, whatever the clock says", at.size() == 5 && at[0] == 7000 && at[1] == 12000);
  }
  {
    VoiceRepeater r;
    check("a silent banner says nothing for a minute", run(r, 0, 60000, SAY_NONE).empty());
  }
  {
    VoiceRepeater r;
    run(r, 0, 2000, SAY_NO_BOTTLE);
    auto at = run(r, 2100, 2100, SAY_BAG_EMPTY);
    check("a new banner 2.1 s later is spoken at once", at.size() == 1);
  }
  {
    VoiceRepeater r;
    run(r, 0, 0, SAY_NO_BOTTLE);
    auto at = run(r, 100, 7000, SAY_BAG_EMPTY);
    check("a new banner 0.1 s later waits until 1.5 s after the last phrase", at.size() == 2 && at[0] == 1500 && at[1] == 6500);
  }
  {
    VoiceRepeater r;
    std::vector<uint32_t> at;
    for (uint32_t t = 0; t <= 20000; t += 100) {
      uint8_t want = (t / 100) % 2 ? SAY_BAG_EMPTY : SAY_NO_BOTTLE;  // a banner that flickers every 0.1 s
      if (r.update(t, want) != SAY_NONE) at.push_back(t);
    }
    check("a flickering banner speaks at most every 1.5 s", at.size() <= 14 && at.size() >= 2);
  }
  {
    VoiceRepeater r;
    run(r, 0, 10000, SAY_NO_BOTTLE);
    run(r, 10100, 12000, SAY_NONE);
    auto at = run(r, 12100, 12100, SAY_NO_BOTTLE);
    check("event gone and back: spoken again at once", at.size() == 1);
  }
  {
    VoiceRepeater r;
    uint32_t t0 = 0xFFFFFF00u;  // millis() rolls over after about 49.7 days
    std::vector<uint32_t> at;
    for (uint32_t i = 0; i <= 20000; i += 100)
      if (r.update(t0 + i, SAY_FLOW_STOPPED) != SAY_NONE) at.push_back(i);
    check("repeat timing survives the millis() rollover", at.size() == 5 && at[1] == 5000 && at[4] == 20000);
  }
  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
