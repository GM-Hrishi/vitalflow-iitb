// PC test for infusion.h. From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o infusion_test infusion_test.cpp && ./infusion_test
#include <cstdio>
#include <cstring>

#include "../infusion.h"

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

static const uint64_t EPOCH = 1796000000000ULL;  // some time in Dec 2026

int main() {
  {
    Infusion i;
    check("defaults: idle, 100 mL, 0/1, rev 0",
          i.state == INF_IDLE && i.doseVolumeMl == 100 && i.dosesDone == 0 && i.dosesTotal == 1 && i.rev == 0 &&
              i.elapsedSec(5000) == 0);
  }
  {
    Infusion i;
    check("Start from idle", i.start(1000, EPOCH) && i.state == INF_RUNNING && i.startedAt == EPOCH && i.rev == 1);
    check("elapsed counts while running", i.elapsedSec(11000) == 10);
    check("Start while running is ignored", !i.start(12000, EPOCH) && i.rev == 1);
    check("Pause", i.pause(21000) && i.state == INF_PAUSED && i.elapsedSec(21000) == 20 && i.rev == 2);
    check("elapsed frozen while paused", i.elapsedSec(500000) == 20);
    check("Pause while paused is ignored", !i.pause(30000));
    check("Resume keeps startedAt and adds on", i.start(100000, EPOCH + 99000) && i.startedAt == EPOCH && i.elapsedSec(105000) == 25);
  }
  {
    Infusion i;
    i.toggleRun(0, EPOCH);
    bool running = i.state == INF_RUNNING;
    i.toggleRun(3000, EPOCH);
    check("toggleRun starts then pauses", running && i.state == INF_PAUSED && i.elapsedSec(9000) == 3);
  }
  {
    Infusion i;
    i.start(0xFFFFF000u, EPOCH);  // millis() about to wrap
    check("elapsed survives the millis() wrap", i.elapsedSec(0x00001000u) == 8);
  }
  {
    Infusion i;
    i.setField(IF_DOSES_TOTAL, 3, 0);
    i.start(0, EPOCH);
    check("Dose +1", i.doseDone(1000) && i.dosesDone == 1 && i.state == INF_RUNNING);
    i.doseDone(2000);
    check("Dose +1 below the total keeps running", i.dosesDone == 2 && i.state == INF_RUNNING);
    check("Dose +1 reaching the total sets done", i.doseDone(60000) && i.dosesDone == 3 && i.state == INF_DONE);
    check("done freezes the timer", i.elapsedSec(60000) == 60 && i.elapsedSec(999999) == 60);
    uint32_t rev = i.rev;
    check("Dose +1 while done is ignored", !i.doseDone(70000) && i.dosesDone == 3 && i.rev == rev);
    check("Start while done is ignored", !i.start(70000, EPOCH) && i.state == INF_DONE);
    check("Reset: idle, 0 elapsed, 0 startedAt, 0 doses, volume and total kept",
          i.reset() && i.state == INF_IDLE && i.elapsedSec(80000) == 0 && i.startedAt == 0 && i.dosesDone == 0 &&
              i.dosesTotal == 3 && i.doseVolumeMl == 100 && i.rev == rev + 1);
    check("Reset of a fresh course changes nothing", !i.reset() && i.rev == rev + 1);
  }
  {
    Infusion i;
    check("Dose +1 while idle with total 1 completes the course", i.doseDone(0) && i.state == INF_DONE && i.elapsedSec(5000) == 0);
  }
  {
    Infusion i;
    check("dose volume 1..2000", !i.setField(IF_DOSE_ML, 0, 0) && !i.setField(IF_DOSE_ML, 2001, 0) &&
                                     i.setField(IF_DOSE_ML, 1, 0) && i.setField(IF_DOSE_ML, 2000, 0) && i.doseVolumeMl == 2000);
    check("doses total 1..99", !i.setField(IF_DOSES_TOTAL, 0, 0) && !i.setField(IF_DOSES_TOTAL, 100, 0) &&
                                   i.setField(IF_DOSES_TOTAL, 99, 0) && i.dosesTotal == 99);
    check("doses done 0..total", !i.setField(IF_DOSES_DONE, 100, 0) && !i.setField(IF_DOSES_DONE, -1, 0) &&
                                     i.setField(IF_DOSES_DONE, 98, 0) && i.dosesDone == 98 && i.state == INF_IDLE);
    uint32_t rev = i.rev;
    check("an unchanged value is no change", !i.setField(IF_DOSES_DONE, 98, 0) && i.rev == rev);
  }
  {
    Infusion i;
    i.setField(IF_DOSES_TOTAL, 4, 0);
    i.start(0, EPOCH);
    i.doseDone(1000);
    i.doseDone(2000);
    check("lowering the total to the count completes the course",
          i.setField(IF_DOSES_TOTAL, 2, 10000) && i.state == INF_DONE && i.dosesDone == 2 && i.elapsedSec(50000) == 10);
    check("lowering the total below the count clamps the count", i.setField(IF_DOSES_TOTAL, 1, 10000) && i.dosesDone == 1);
    check("raising the total reopens the course as paused",
          i.setField(IF_DOSES_TOTAL, 5, 20000) && i.state == INF_PAUSED && i.elapsedSec(90000) == 10);
    check("editing the count to the total completes it again", i.setField(IF_DOSES_DONE, 5, 0) && i.state == INF_DONE);
    check("editing the count down reopens it as paused", i.setField(IF_DOSES_DONE, 4, 0) && i.state == INF_PAUSED);
  }
  {
    Infusion i;
    i.doseDone(0);  // done with nothing ever started
    i.setField(IF_DOSES_TOTAL, 2, 0);
    check("reopening a course that never ran goes back to idle", i.state == INF_IDLE);
  }
  {
    Infusion i;
    i.start(5000, 0);
    check("Start before NTP leaves startedAt pending", i.startedAt == 0 && i.startedAtPending);
    uint32_t rev = i.rev;
    check("clock sync fills startedAt back-dated to the Start",
          i.clockSynced(65000, EPOCH) && i.startedAt == EPOCH - 60000 && !i.startedAtPending && i.rev == rev + 1);
    check("a second sync changes nothing", !i.clockSynced(70000, EPOCH + 5000) && i.startedAt == EPOCH - 60000);
  }
  {
    Infusion i;
    i.start(5000, 0);
    i.reset();
    check("Reset drops a pending startedAt", !i.clockSynced(6000, EPOCH) && i.startedAt == 0);
  }
  {
    Infusion i;
    i.setField(IF_DOSES_TOTAL, 3, 0);
    i.setField(IF_DOSE_ML, 250, 0);
    i.start(0, EPOCH);
    i.doseDone(1000);
    InfusionBlob b = infToBlob(i, 3723000);  // saved while running at 1:02:03
    Infusion r;
    check("a running course comes back paused with the saved elapsed",
          infFromBlob(b, r) && r.state == INF_PAUSED && r.needsStart && r.elapsedSec(999999) == 3723 && r.dosesDone == 1 &&
              r.dosesTotal == 3 && r.doseVolumeMl == 250 && r.startedAt == EPOCH && r.rev == i.rev);
    check("Start after the reboot clears Press Start and keeps startedAt",
          r.start(10, EPOCH + 9999999) && !r.needsStart && r.startedAt == EPOCH && r.elapsedSec(1010) == 3724);
  }
  {
    Infusion i;
    Infusion r;
    check("an idle course comes back idle, no Press Start", infFromBlob(infToBlob(i, 0), r) && r.state == INF_IDLE && !r.needsStart);
    i.doseDone(0);
    check("a done course comes back done, no Press Start", infFromBlob(infToBlob(i, 0), r) && r.state == INF_DONE && !r.needsStart);
  }
  {
    Infusion i, r;
    r.doseVolumeMl = 777;
    InfusionBlob b = infToBlob(i, 0);
    InfusionBlob bad = b;
    bad.version = 2;
    bool v = !infFromBlob(bad, r);
    bad = b;
    bad.state = 4;
    bool st = !infFromBlob(bad, r);
    bad = b;
    bad.doseVolumeMl = 0;
    bool vol = !infFromBlob(bad, r);
    bad = b;
    bad.dosesTotal = 100;
    bool tot = !infFromBlob(bad, r);
    bad = b;
    bad.dosesDone = 2;
    bool done = !infFromBlob(bad, r);
    check("invalid records are rejected and leave the course untouched", v && st && vol && tot && done && r.doseVolumeMl == 777);
  }
  check("NVS record is a fixed 32 bytes", sizeof(InfusionBlob) == 32);
  {
    Infusion i;
    i.setField(IF_DOSES_TOTAL, 12, 0);
    i.setField(IF_DOSES_DONE, 3, 0);
    i.start(0, EPOCH);
    char buf[32];
    infFooterText(i, 3723000, buf, sizeof(buf));
    check("footer text T hh:mm:ss  D n/m", std::strcmp(buf, "T 01:02:03  D 3/12") == 0);
    infFooterText(i, 100u * 3600000u, buf, sizeof(buf));
    check("footer past 99 h still fits 26 chars", std::strcmp(buf, "T 100:00:00  D 3/12") == 0 && std::strlen(buf) <= 26);
  }

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
