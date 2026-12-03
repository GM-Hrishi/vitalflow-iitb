#pragma once
/*
 * Unusual flow events (flow_events.h) on flash: fixed 16-byte records in a ring
 * file on FFat (mounted by the offline log), index in NVS "dtevt". Uploaded to
 * events/<bed>/<epoch ms of the start> once Wi-Fi and NTP are up; kept while
 * offline. Times use the offline log's boot table, exactly as history does
 * (approxTime:true for a boot that never synced). The newest 16 are also kept
 * in RAM for the Events screen.
 */
#include "offline_log.h"
#include "flow_events.h"

struct __attribute__((packed)) EventRec {
  uint32_t upMs;       // millis() when the condition started
  uint16_t boot;       // boot id (offline log)
  uint8_t type;        // FlowEventType
  uint8_t rsv;
  uint16_t durationS;
  uint16_t expected;   // mL/hr, 0 = no order
  float peak;          // mL/hr
};
static_assert(sizeof(EventRec) == 16, "EventRec must stay 16 bytes");

const uint32_t EVT_CAPACITY = 4096;  // 64 KB
const uint8_t EVT_RECENT = 16;
const char *EVT_PATH = "/ffat/dt_events.bin";

struct EventsLog {
  SemaphoreHandle_t mtx = nullptr;
  bool ok = false;
  uint32_t written = 0, uploaded = 0;
  EventRec recent[EVT_RECENT];  // oldest first
  uint8_t recentN = 0;

  void lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  void unlock() { xSemaphoreGive(mtx); }

  void saveIndex() {
    Preferences p;
    p.begin("dtevt", false);
    p.putULong("w", written);
    p.putULong("u", uploaded);
    p.end();
  }

  void pushRecent(const EventRec &r) {
    if (recentN == EVT_RECENT) {
      memmove(recent, recent + 1, sizeof(EventRec) * (EVT_RECENT - 1));
      recentN--;
    }
    recent[recentN++] = r;
  }

  // fsOk: FFat is mounted (logbook.ok).
  void begin(bool fsOk) {
    mtx = xSemaphoreCreateMutex();
    ok = fsOk;
    Preferences p;
    p.begin("dtevt", true);
    written = p.getULong("w", 0);
    uploaded = p.getULong("u", 0);
    p.end();
    if (!ok) {
      Serial.println("Events: no flash, events are shown but not kept or uploaded.");
      return;
    }
    uint32_t avail = written < EVT_CAPACITY ? written : EVT_CAPACITY;
    uint32_t n = avail < EVT_RECENT ? avail : EVT_RECENT;
    FILE *f = fopen(EVT_PATH, "rb");
    if (f) {
      for (uint32_t seq = written - n; seq < written; seq++) {
        EventRec r;
        fseek(f, (long)(seq % EVT_CAPACITY) * sizeof(EventRec), SEEK_SET);
        if (fread(&r, sizeof(r), 1, f) == 1) pushRecent(r);
      }
      fclose(f);
    }
    Serial.printf("Events: %lu logged, %lu waiting to upload\n", (unsigned long)written, (unsigned long)backlog());
  }

  uint32_t backlogLocked() {
    if (written - uploaded > EVT_CAPACITY) uploaded = written - EVT_CAPACITY;
    return written - uploaded;
  }
  uint32_t backlog() {
    if (!mtx) return 0;
    lock();
    uint32_t b = ok ? backlogLocked() : 0;
    unlock();
    return b;
  }

  void append(EventRec r) {
    lock();
    // The upload key is the start time: two events can never share one.
    if (recentN && recent[recentN - 1].boot == r.boot && recent[recentN - 1].upMs == r.upMs) r.upMs++;
    pushRecent(r);
    if (ok) {
      FILE *f = fopen(EVT_PATH, "r+b");
      if (!f) f = fopen(EVT_PATH, "w+b");
      if (f && fseek(f, (long)(written % EVT_CAPACITY) * sizeof(EventRec), SEEK_SET) == 0 &&
          fwrite(&r, sizeof(r), 1, f) == 1) {
        written++;
        saveIndex();
      } else {
        Serial.println("Events: flash write FAILED");
      }
      if (f) fclose(f);
    }
    unlock();
  }

  // Newest first.
  uint8_t copyRecent(EventRec *out) {
    lock();
    uint8_t n = recentN;
    for (uint8_t i = 0; i < n; i++) out[i] = recent[n - 1 - i];
    unlock();
    return n;
  }

  // JSON object of up to maxN waiting events for a PATCH to events/<bed>.json.
  // Returns the sequence to commit on success, 0 when nothing is ready.
  uint32_t nextBatch(String &json, OfflineLog &log, uint8_t maxN) {
    if (!ok) return 0;
    lock();
    backlogLocked();
    uint32_t start = uploaded, end = written;
    if (end - start > maxN) end = start + maxN;
    if (end == start) { unlock(); return 0; }
    FILE *f = fopen(EVT_PATH, "rb");
    if (!f) { unlock(); return 0; }
    json = "{";
    bool first = true;
    char buf[200];
    for (uint32_t seq = start; seq < end; seq++) {
      EventRec r;
      fseek(f, (long)(seq % EVT_CAPACITY) * sizeof(EventRec), SEEK_SET);
      if (fread(&r, sizeof(r), 1, f) != 1) {
        end = seq;  // commit only what was read
        break;
      }
      bool approx;
      int64_t base = log.bootEpoch(r.boot, approx);
      if (!base) continue;  // boot evicted from the table: no way to date it
      int n = snprintf(buf, sizeof(buf), "%s\"%llu\":{\"type\":\"%s\",\"durationS\":%u,\"expectedFlow\":%u", first ? "" : ",",
                       (unsigned long long)(base + r.upMs), flowEventName(r.type), r.durationS, r.expected);
      if (r.type == FE_FAST || r.type == FE_SLOW) n += snprintf(buf + n, sizeof(buf) - n, ",\"peakFlow\":%.1f", r.peak);
      if (approx) n += snprintf(buf + n, sizeof(buf) - n, ",\"approxTime\":true");
      snprintf(buf + n, sizeof(buf) - n, "}");
      json += buf;
      first = false;
    }
    fclose(f);
    json += "}";
    unlock();
    return end == start ? 0 : end;
  }

  void commit(uint32_t seq) {
    lock();
    if ((int32_t)(seq - uploaded) > 0) uploaded = seq;
    saveIndex();
    unlock();
  }
};
