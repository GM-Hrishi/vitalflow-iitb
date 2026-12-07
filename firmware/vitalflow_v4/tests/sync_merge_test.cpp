// PC test for sync_merge.h (parser and last-write-wins merge). From
// firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o sync_merge_test sync_merge_test.cpp && ./sync_merge_test
#include <cstdio>
#include <cstring>

#include "../sync_merge.h"

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

static bool parse(const char *json, ControlSnapshot &c) { return parseControl(json, std::strlen(json), c); }

static const uint64_t T = 1796000000000ULL;

int main() {
  // ---- parser
  {
    ControlSnapshot c;
    check("null body = nothing written yet", parse("null", c) && !c.inf.present && !c.cfg.present && !c.vitalsOn.present);
    check("empty object", parse("{}", c) && !c.inf.present);
    check("not JSON is rejected", !parse("<html>", c) && !parse("{\"infusion\":{", c) && !parse("", c));
  }
  {
    ControlSnapshot c;
    const char *j =
        "{\"cfg\":{\"devPct\":20,\"lowPct\":15,\"rxMlHr\":120,\"updatedAt\":1796000000500,\"updatedBy\":\"web\","
        "\"volumeMl\":500},"
        "\"infusion\":{\"dosesDone\":1,\"dosesTotal\":3,\"doseVolumeMl\":250,\"rev\":7,\"state\":\"running\","
        "\"updatedAt\":1796000000000,\"updatedBy\":\"web\"},"
        "\"vitalsOn\":{\"updatedAt\":1796000000900,\"updatedBy\":\"web\",\"v\":false}}";
    bool ok = parse(j, c);
    check("full control node parses", ok && c.inf.present && c.inf.valid && c.cfg.valid && c.vitalsOn.valid);
    check("infusion fields", c.inf.state == INF_RUNNING && c.inf.dosesDone == 1 && c.inf.dosesTotal == 3 &&
                                 c.inf.doseVolumeMl == 250 && c.inf.rev == 7 && c.inf.updatedAt == T);
    check("each sub-object keeps its own updatedAt", c.cfg.updatedAt == T + 500 && c.vitalsOn.updatedAt == T + 900);
    check("cfg fields", c.cfg.rxMlHr == 120 && c.cfg.devPct == 20 && c.cfg.lowPct == 15 && c.cfg.volumeMl == 500);
    check("vitalsOn false", !c.vitalsOn.v);
  }
  {
    ControlSnapshot c;
    // Pretty-printed, keys in another order, a string holding braces and a quote.
    const char *j =
        "{ \"note\" : \"x}{\\\"y\" ,\n \"infusion\" : { \"updatedBy\":\"web\", \"updatedAt\" : 1796000000000 ,"
        " \"state\":\"idle\", \"rev\":0, \"dosesTotal\":1, \"dosesDone\":0, \"doseVolumeMl\":100 } }";
    check("whitespace, key order and braces inside strings", parse(j, c) && c.inf.valid && c.inf.state == INF_IDLE);
  }
  {
    ControlSnapshot c;
    check("missing sub-objects stay absent",
          parse("{\"cfg\":{\"rxMlHr\":0,\"devPct\":30,\"lowPct\":10,\"volumeMl\":100,\"updatedAt\":5}}", c) &&
              !c.inf.present && c.cfg.valid && !c.vitalsOn.present);
    check("null sub-objects count as absent", parse("{\"infusion\":null,\"cfg\":null,\"vitalsOn\":null}", c) &&
                                                  !c.inf.present && !c.cfg.present && !c.vitalsOn.present);
  }
  {
    ControlSnapshot c;
    // The updatedAt of cfg must not be read for infusion, which has none.
    parse("{\"infusion\":{\"state\":\"paused\",\"rev\":2,\"dosesTotal\":2,\"dosesDone\":0,\"doseVolumeMl\":100},"
          "\"cfg\":{\"updatedAt\":1796000000000}}",
          c);
    check("updatedAt is read inside its own sub-object only", c.inf.present && !c.inf.valid);
  }
  {
    ControlSnapshot c;
    const char *bad[] = {
        "{\"infusion\":{\"state\":\"walking\",\"rev\":1,\"dosesTotal\":1,\"dosesDone\":0,\"doseVolumeMl\":100,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":1,\"dosesDone\":0,\"doseVolumeMl\":0,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":100,\"dosesDone\":0,\"doseVolumeMl\":100,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":2,\"dosesDone\":3,\"doseVolumeMl\":100,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":-1,\"dosesTotal\":2,\"dosesDone\":0,\"doseVolumeMl\":100,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":2.5,\"dosesDone\":0,\"doseVolumeMl\":100,\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":2,\"dosesDone\":0,\"doseVolumeMl\":\"100\",\"updatedAt\":5}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":2,\"dosesDone\":0,\"doseVolumeMl\":100,\"updatedAt\":0}}",
        "{\"infusion\":{\"state\":\"idle\",\"rev\":1,\"dosesTotal\":2,\"dosesDone\":0,\"doseVolumeMl\":100}}",
    };
    bool allInvalid = true;
    for (const char *j : bad) {
      parse(j, c);
      if (!c.inf.present || c.inf.valid) allInvalid = false;
    }
    check("out-of-range, wrong-type or missing infusion fields are invalid", allInvalid);
    parse("{\"cfg\":{\"rxMlHr\":1000,\"devPct\":30,\"lowPct\":10,\"volumeMl\":100,\"updatedAt\":5}}", c);
    bool rxBad = c.cfg.present && !c.cfg.valid;
    parse("{\"cfg\":{\"rxMlHr\":0,\"devPct\":4,\"lowPct\":10,\"volumeMl\":100,\"updatedAt\":5}}", c);
    bool devBad = !c.cfg.valid;
    parse("{\"cfg\":{\"rxMlHr\":0,\"devPct\":30,\"lowPct\":10,\"volumeMl\":49,\"updatedAt\":5}}", c);
    check("cfg outside the TFT limits is invalid", rxBad && devBad && !c.cfg.valid);
    parse("{\"vitalsOn\":{\"v\":\"no\",\"updatedAt\":5}}", c);
    check("vitalsOn with a non-bool is invalid", c.vitalsOn.present && !c.vitalsOn.valid);
  }

  // ---- last write wins
  {
    SyncMeta m = {};
    m.updatedAt = T;
    check("newer remote wins", remoteIsNewer(T + 1, 0, m, 5, true));
    check("older remote loses", !remoteIsNewer(T - 1, 99, m, 5, true));
    check("infusion tie: higher rev wins", remoteIsNewer(T, 6, m, 5, true));
    check("infusion tie: equal or lower rev keeps the device", !remoteIsNewer(T, 5, m, 5, true) && !remoteIsNewer(T, 4, m, 5, true));
    check("other ties keep the device", !remoteIsNewer(T, 99, m, 5, false));
    SyncMeta fresh = {};
    check("a never-changed device copy loses to any web write", remoteIsNewer(1, 0, fresh, 0, false));
    m.pending = 1;
    check("a pending (unstamped) local change is never overwritten", !remoteIsNewer(T + 1000, 0, m, 5, true));
  }
  {
    SyncMeta m = {};
    syncStampLocal(m, T, 3, 1000);
    check("local stamp with the clock synced", m.updatedAt == T && !m.pending && !m.byWeb);
    syncTakeRemote(m, T + 50);
    check("taking a remote copy", m.updatedAt == T + 50 && m.byWeb);
    syncStampLocal(m, 0, 3, 5000);
    check("local stamp before NTP is pending", m.pending && m.pendingBoot == 3 && m.pendingMs == 5000 && !m.byWeb);
    check("restamp waits for the clock", !syncRestamp(m, 3, 9000, 0, 0) && m.pending);
    check("restamp in the same boot back-dates to the change", syncRestamp(m, 3, 65000, T, 0) && m.updatedAt == T - 60000 && !m.pending);
    check("restamp of a stamped copy does nothing", !syncRestamp(m, 3, 70000, T + 9, 0) && m.updatedAt == T - 60000);
    syncStampLocal(m, 0, 3, 5000);
    check("restamp from an earlier boot uses that boot's epoch", syncRestamp(m, 4, 1000, T, (int64_t)(T - 3600000)) &&
                                                                     m.updatedAt == T - 3600000 + 5000);
    syncStampLocal(m, 0, 3, 5000);
    check("restamp with no time base counts as now", syncRestamp(m, 4, 1000, T, 0) && m.updatedAt == T);
  }
  {
    // A web change made while the nurse edited: held, then the nurse's later save wins.
    SyncMeta m = {};
    syncStampLocal(m, T, 1, 0);
    uint64_t webAt = T + 10000;  // web writes during the edit
    syncStampLocal(m, T + 20000, 1, 20000);  // nurse confirms the edit later
    check("hold while editing: the nurse's later save beats the held web change", !remoteIsNewer(webAt, 0, m, 0, false));
  }
  check("SyncMeta is a fixed 16-byte record", sizeof(SyncMeta) == 16);

  // ---- applying a web infusion
  {
    Infusion i;
    RemoteInfusion r;
    r.valid = r.present = true;
    r.state = INF_RUNNING;
    r.doseVolumeMl = 250;
    r.dosesTotal = 3;
    r.dosesDone = 0;
    r.rev = 1;
    infApplyRemote(i, r, 1000, T);
    check("web Start: running, fields taken, web rev",
          i.state == INF_RUNNING && i.doseVolumeMl == 250 && i.dosesTotal == 3 && i.rev == 1 && i.startedAt == T);
    r.state = INF_PAUSED;
    r.dosesDone = 1;
    r.rev = 9;
    infApplyRemote(i, r, 61000, T);
    check("web Pause and dose count", i.state == INF_PAUSED && i.dosesDone == 1 && i.elapsedSec(99999) == 60 && i.rev == 9);
    r.state = INF_RUNNING;
    r.dosesDone = 3;
    r.rev = 10;
    infApplyRemote(i, r, 70000, T);
    check("web count reaching the total: done, Start ignored, timer frozen",
          i.state == INF_DONE && i.elapsedSec(999999) == 60 && i.rev == 10);
    r.state = INF_IDLE;
    r.dosesDone = 0;
    r.doseVolumeMl = 500;
    r.rev = 11;
    infApplyRemote(i, r, 80000, T);
    check("web idle = Reset, new volume kept",
          i.state == INF_IDLE && i.elapsedSec(80000) == 0 && i.startedAt == 0 && i.dosesDone == 0 && i.doseVolumeMl == 500 &&
              i.dosesTotal == 3 && i.rev == 11);
  }
  {
    Infusion i;
    i.setField(IF_DOSES_TOTAL, 4, 0);
    i.start(0, T);
    i.doseDone(0);
    i.doseDone(0);
    RemoteInfusion r;
    r.valid = r.present = true;
    r.state = INF_RUNNING;
    r.doseVolumeMl = 100;
    r.dosesTotal = 1;
    r.dosesDone = 1;
    r.rev = 3;
    infApplyRemote(i, r, 5000, T);
    check("web lowering the total below the count clamps and completes", i.dosesTotal == 1 && i.dosesDone == 1 && i.state == INF_DONE);
    i.restoreAfterBoot();
    Infusion j;
    j.start(0, T);
    j.pause(1000);
    j.restoreAfterBoot();
    r.state = INF_RUNNING;
    r.dosesTotal = 5;
    r.dosesDone = 0;
    infApplyRemote(j, r, 2000, T);
    check("web Start after a reboot clears Press Start", j.state == INF_RUNNING && !j.needsStart);
  }

  // ---- hardware test request (control/<bed>/test)
  {
    ControlSnapshot c;
    parse("{\"test\":{\"id\":\"bag_empty\",\"kind\":\"say\",\"n\":1734512345,\"updatedAt\":1796000000000,\"updatedBy\":\"web\"}}", c);
    check("valid say parses", c.test.present && c.test.valid && std::strcmp(c.test.kind, "say") == 0 &&
                                  std::strcmp(c.test.id, "bag_empty") == 0 && c.test.n == 1734512345u && c.test.updatedAt == T);
    check("  ... its id maps to SayId 1", testIdIndex(TEST_SAY_IDS, TEST_SAY_COUNT, c.test.id) == 1);
    parse("{\"test\":{\"id\":\"purple\",\"kind\":\"led\",\"n\":7,\"updatedAt\":1796000000000,\"updatedBy\":\"web\"}}", c);
    check("valid led parses", c.test.valid && std::strcmp(c.test.kind, "led") == 0 && testIdIndex(TEST_LED_IDS, TEST_LED_COUNT, c.test.id) == 2);
    parse("{\"test\":{\"id\":\"unresponsive\",\"kind\":\"say\",\"n\":2147483647,\"updatedAt\":1796000000000}}", c);
    check("n = 2147483647 and the last phrase are accepted", c.test.valid && c.test.n == 2147483647u &&
                                                           testIdIndex(TEST_SAY_IDS, TEST_SAY_COUNT, c.test.id) == 10);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"beep\",\"n\":5,\"updatedAt\":1796000000000}}", c);
    check("unknown kind is invalid but present", c.test.present && !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"say\",\"n\":5,\"updatedAt\":1796000000000}}", c);
    check("led id on a say kind is invalid", c.test.present && !c.test.valid);
    parse("{\"test\":{\"id\":\"hr_low\",\"kind\":\"led\",\"n\":5,\"updatedAt\":1796000000000}}", c);
    check("say id on a led kind is invalid", !c.test.valid);
    parse("{\"test\":{\"id\":\"nope\",\"kind\":\"say\",\"n\":5,\"updatedAt\":1796000000000}}", c);
    check("unknown id is invalid", c.test.present && !c.test.valid);
    parse("{\"test\":{\"id\":\"a_very_long_phrase_id_here\",\"kind\":\"say\",\"n\":5,\"updatedAt\":1796000000000}}", c);
    check("too long an id is invalid, not a crash", c.test.present && !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"led\",\"updatedAt\":1796000000000}}", c);
    check("missing n is invalid", c.test.present && !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"led\",\"n\":0,\"updatedAt\":1796000000000}}", c);
    check("n = 0 is invalid", !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"led\",\"n\":2147483648,\"updatedAt\":1796000000000}}", c);
    check("n = 2147483648 is invalid", !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"led\",\"n\":1.5,\"updatedAt\":1796000000000}}", c);
    check("a fractional n is invalid", !c.test.valid);
    parse("{\"test\":{\"id\":\"red\",\"kind\":\"led\",\"n\":5}}", c);
    check("missing updatedAt is invalid (it cannot be checked for age)", c.test.present && !c.test.valid);
    parse("{\"cfg\":{\"devPct\":20,\"lowPct\":15,\"rxMlHr\":120,\"updatedAt\":1796000000500,\"volumeMl\":500}}", c);
    check("test absent: not present, not an error", !c.test.present && !c.test.valid && c.cfg.valid);
    parse("{\"test\":null}", c);
    check("test null: not present", !c.test.present);
    parse("{\"test\":{\"id\":\"green\",\"kind\":\"led\",\"n\":9,\"updatedAt\":1796000000000},"
          "\"vitalsOn\":{\"updatedAt\":1796000000900,\"v\":true}}", c);
    check("test next to other sub-objects", c.test.valid && c.vitalsOn.valid && c.vitalsOn.v);
  }
  {
    const uint64_t NOW = T + 100000;
    check("fresh request runs", testShouldRun(5, 4, NOW - 4000, NOW, true));
    check("exactly 30 s old runs", testShouldRun(5, 4, NOW - 30000, NOW, true));
    check("same n twice does not run", !testShouldRun(5, 5, NOW - 1000, NOW, true));
    check("31 s old is stale", !testShouldRun(5, 4, NOW - 31000, NOW, true));
    check("30 s in the future runs", testShouldRun(5, 4, NOW + 30000, NOW, true));
    check("31 s in the future is stale", !testShouldRun(5, 4, NOW + 31000, NOW, true));
    check("clock not synced: never runs", !testShouldRun(5, 4, NOW - 1000, NOW, false));
    check("no epoch yet: never runs", !testShouldRun(5, 4, NOW - 1000, 0, true));
    check("first request after boot (lastN 0) runs", testShouldRun(1, 0, NOW, NOW, true));
  }

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
