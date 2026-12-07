#pragma once
/*
 * Bottle tracker: tells a bottle that was TAKEN OFF from a bottle that RAN EMPTY.
 *
 * Why: the empty set (bottle + tube, about 14 to 16 g) sits inside the "empty bottle" weight
 * band. Lifting a full bottle off the hook drops the weight into that band, so the unit read it
 * as an empty bottle (red LED, "Bag empty") until the weight finally fell under the presence
 * threshold. A bottle really running dry loses weight slowly (a fast drip is 0.3 g/s); a bottle
 * lifted off loses 20 g or more at once.
 *
 * Rules (update() is called once per good HX711 sample, about 10.9 per second):
 *   1. Presence still starts from the plain threshold (presentRaw, set by the sketch).
 *   2. SHARP DROP: the weight falls BOTTLE_REMOVE_DROP_G or more below its recent level (a slow
 *      average that follows a drain easily) and stays there BOTTLE_REMOVE_CONFIRM_MS. A bump or a
 *      hand knocking the bottle is shorter than that and changes nothing.
 *      - It lands in the empty band (empty set left on the hook): REMOVED. Presence is forced off,
 *        so there is no empty alarm and the screen says HANG IV BOTTLE.
 *      - It lands above the empty band (a lighter bottle took its place, or the bottle was lifted
 *        and put back lower): not removed. The recent level is rebased and justDropped is set so
 *        the sketch resets the flow history (the old slope no longer means anything).
 *      If the swing of the hook takes the weight under the presence threshold before the 1.5 s are
 *      over, and a bottle was hanging just before (20 g or more higher), that also counts as REMOVED.
 *   3. REMOVED is kept until a bottle is hung again: after BOTTLE_SETTLE_AFTER_REMOVE_MS (the swing
 *      dies down) the weight must rise BOTTLE_REHANG_RISE_G or more above the level it settled at,
 *      for BOTTLE_REHANG_CONFIRM_MS. The settled level follows slow creep and swing, so those
 *      never count as a bottle.
 *   4. reset() on a load cell fault or reconnect.
 *
 * Known limits: an empty bottle hung on a bare tube looks like the tube alone (within the
 * rise threshold) and stays HANG IV BOTTLE. A removal that leaves less than BOTTLE_REMOVE_DROP_G
 * (for example taking an already empty bottle off) is not a sharp drop; it is seen only when the
 * weight falls under the presence threshold.
 */
#include <math.h>
#include <stdint.h>

const float BOTTLE_REMOVE_DROP_G = 20.0f;
const uint32_t BOTTLE_REMOVE_CONFIRM_MS = 1500;
const float BOTTLE_REHANG_RISE_G = 10.0f;
const uint32_t BOTTLE_REHANG_CONFIRM_MS = 2000;
const uint32_t BOTTLE_SETTLE_AFTER_REMOVE_MS = 4000;  // hook swing dies down; no re-hang check yet

struct BottleTracker {
  bool removed = false;
  bool justRemoved = false, justDropped = false, justHung = false;  // true for one update() only
  float dropG = 0;                                                   // size of the last sharp drop
  float ref = NAN;   // recent level of the hung weight
  float base = 0;    // level the weight settled at after a removal
  bool dropping = false, rising = false;
  uint32_t dropSince = 0, riseSince = 0, removedAt = 0;

  void reset() {
    removed = justRemoved = justDropped = justHung = false;
    ref = NAN;
    dropping = rising = false;
  }

  // gross: filtered weight (g). presentRaw: gross is over the presence threshold.
  // emptyBandG: highest gross still counted as an empty bottle (empty weight + empty limit).
  // Returns whether a bottle is hung.
  bool update(uint32_t now, float gross, bool presentRaw, float emptyBandG) {
    justRemoved = justDropped = justHung = false;
    if (removed) {
      if (now - removedAt < BOTTLE_SETTLE_AFTER_REMOVE_MS) {
        base += (gross - base) * 0.1f;
        rising = false;
        return false;
      }
      if (gross - base >= BOTTLE_REHANG_RISE_G) {
        if (!rising) {
          rising = true;
          riseSince = now;
        }
        if (now - riseSince >= BOTTLE_REHANG_CONFIRM_MS) {
          removed = false;
          rising = dropping = false;
          justHung = true;
          ref = gross;
          return presentRaw;
        }
      } else {
        rising = false;
        base += (gross - base) * 0.02f;
      }
      return false;
    }
    if (!presentRaw) {
      // The weight fell under the presence threshold. If a bottle was hanging a moment ago
      // (ref well above this reading) it was lifted off and the hook swing took it below the
      // threshold before the 1.5 s check could finish: treat it as a removal. A bottle that ran
      // dry slowly has ref close to this reading, so it is not.
      bool lifted = !isnan(ref) && (ref - gross >= BOTTLE_REMOVE_DROP_G);
      ref = NAN;
      dropping = false;
      if (lifted) {
        removed = true;
        justRemoved = true;
        base = gross;
        rising = false;
        removedAt = now;
      }
      return false;
    }
    if (isnan(ref)) ref = gross;
    float gap = ref - gross;
    if (gap >= BOTTLE_REMOVE_DROP_G) {
      if (!dropping) {
        dropping = true;
        dropSince = now;
      }
      if (now - dropSince >= BOTTLE_REMOVE_CONFIRM_MS) {
        dropping = false;
        dropG = gap;
        ref = gross;
        if (gross <= emptyBandG) {
          removed = true;
          justRemoved = true;
          base = gross;
          rising = false;
          removedAt = now;
          return false;
        }
        justDropped = true;
      }
      return true;
    }
    dropping = false;
    ref += (gross - ref) * (gross > ref ? 0.3f : 0.02f);
    return true;
  }
};
