#pragma once
/*
 * Spoken alerts follow the banner on the screen. Whatever event the banner shows is spoken at
 * once, then again every 5 s for as long as that banner stays. A new banner is spoken at once
 * (but no sooner than 1.5 s after the last phrase, so a flickering banner cannot babble).
 * Banners with no phrase (STATUS OK, taring, load cell offline, pulse-ox offline, no Wi-Fi)
 * stay silent. Pure C++ with no Arduino calls: tests/voice_repeat_test.cpp runs it on a PC.
 */
#include <stdint.h>
#include <string.h>

// Same order as PHRASES in voice_alerts_test/make_voice_clips.py. SAY_NO_BOTTLE is the optional
// 12th clip: without it in voice_clips.h the sketch says "Check the bag" instead.
enum SayId : uint8_t {
  SAY_FLUID_LOW, SAY_BAG_EMPTY, SAY_FLOW_FAST, SAY_FLOW_SLOW, SAY_FLOW_STOPPED, SAY_BAG_DISTURBED,
  SAY_HR_LOW, SAY_HR_HIGH, SAY_SPO2_LOW, SAY_IRREGULAR, SAY_UNRESPONSIVE, SAY_NO_BOTTLE
};
const uint8_t SAY_NONE = 255;
const uint32_t VOICE_REPEAT_MS = 5000;
const uint32_t VOICE_MIN_GAP_MS = 1500;

inline bool vrStarts(const char *text, const char *prefix) { return strncmp(text, prefix, strlen(prefix)) == 0; }

// The phrase for the banner text drawBanner() was given, SAY_NONE when it has none.
inline uint8_t sayForBanner(const char *t) {
  if (vrStarts(t, "CHECK PATIENT")) return SAY_UNRESPONSIVE;
  if (vrStarts(t, "HANG IV BOTTLE")) return SAY_NO_BOTTLE;
  if (vrStarts(t, "BOTTLE EMPTY")) return SAY_BAG_EMPTY;
  if (vrStarts(t, "LOW HEART RATE")) return SAY_HR_LOW;
  if (vrStarts(t, "VITALS ALERT")) return SAY_SPO2_LOW;
  if (vrStarts(t, "FLOW STOPPED")) return SAY_FLOW_STOPPED;
  if (vrStarts(t, "PATIENT STRESSED")) return SAY_HR_HIGH;
  if (vrStarts(t, "IRREGULAR HEARTBEAT") || vrStarts(t, "HR OUTSIDE")) return SAY_IRREGULAR;
  if (vrStarts(t, "Unusual flow: ")) {
    const char *k = t + strlen("Unusual flow: ");
    if (vrStarts(k, "fast")) return SAY_FLOW_FAST;
    if (vrStarts(k, "slow")) return SAY_FLOW_SLOW;
    if (vrStarts(k, "stalled")) return SAY_FLOW_STOPPED;
    if (vrStarts(k, "jump")) return SAY_BAG_DISTURBED;
    return SAY_NONE;
  }
  if (vrStarts(t, "FLOW ABOVE")) return SAY_FLOW_FAST;
  if (vrStarts(t, "FLOW BELOW")) return SAY_FLOW_SLOW;
  if (vrStarts(t, "LOW VOLUME")) return SAY_FLUID_LOW;
  return SAY_NONE;
}

struct VoiceRepeater {
  uint8_t current = SAY_NONE;  // the phrase being repeated
  uint32_t lastMs = 0;
  bool spoken = false;         // lastMs is valid

  // Call every pass with the phrase of the banner now shown. Returns the phrase to say now, or SAY_NONE.
  uint8_t update(uint32_t now, uint8_t want) {
    if (want == SAY_NONE) {
      current = SAY_NONE;
      return SAY_NONE;
    }
    uint32_t since = now - lastMs;  // unsigned: safe across the millis() rollover
    bool due = !spoken || (want != current ? since >= VOICE_MIN_GAP_MS : since >= VOICE_REPEAT_MS);
    if (!due) return SAY_NONE;
    current = want;
    lastMs = now;
    spoken = true;
    return want;
  }
};
