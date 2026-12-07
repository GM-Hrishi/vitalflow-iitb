// PC test for menu.h, drives it the way loop() does with simulated button levels.
// From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o menu_test menu_test.cpp && ./menu_test
#include <cstdio>
#include <initializer_list>

#include "../menu.h"

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

struct Sim {
  MenuEngine menu;
  Config cfg = configDefaults();
  uint32_t now = 1000;
  // Everything that happened since the last clear().
  Infusion inf;
  bool opened = false, closed = false, timedOut = false, factoryReset = false;
  int saves = 0, infSaves = 0, runs = 0, doses = 0, resets = 0;
  int wifiOpens = 0, wifiRescans = 0, wifiPick = -1, vitalsToggles = 0;
  int speakerRuns = 0, ledRuns = 0;
  ConfigField savedField = CF_RX;
  uint16_t savedValue = 0;

  void run(uint32_t ms, bool up, bool down, bool select) {
    for (uint32_t t = 0; t < ms; t += 5, now += 5) {
      MenuOutput out;
      menu.tick(now, up, down, select, cfg, out, &inf);
      opened |= out.opened;
      closed |= out.closed;
      timedOut |= out.timedOut;
      factoryReset |= out.factoryReset;
      if (out.saveField) {
        saves++;
        savedField = out.field;
        savedValue = out.value;
        configSet(cfg, out.field, out.value);
      }
      // Applied the way serviceMenu() does.
      if (out.infAction == INF_ACT_RUN) { runs++; inf.toggleRun(now, 0); }
      if (out.infAction == INF_ACT_DOSE) { doses++; inf.doseDone(now); }
      if (out.infAction == INF_ACT_RESET) { resets++; inf.reset(); }
      if (out.infSave) { infSaves++; inf.setField(out.infField, out.infValue, now); }
      if (out.wifiOpened) wifiOpens++;
      if (out.wifiRescan) wifiRescans++;
      if (out.wifiPick >= 0) wifiPick = out.wifiPick;
      if (out.toggleVitals) vitalsToggles++;
      if (out.runTest == MT_SPEAKER) speakerRuns++;
      if (out.runTest == MT_LED) ledRuns++;
    }
  }
  void idle(uint32_t ms) { run(ms, false, false, false); }
  void clickUp() { run(60, true, false, false); idle(60); }
  void clickDown() { run(60, false, true, false); idle(60); }
  void clickSelect() { run(60, false, false, true); idle(60); }
  void open() { run(1600, false, false, true); idle(60); }
  void longSelect() { run(1600, false, false, true); idle(60); }
  void clear() { opened = closed = timedOut = factoryReset = false; saves = infSaves = runs = doses = resets = 0; }
  void openInfusion() {
    open();
    for (int i = 0; i < ITEM_INFUSION; i++) clickDown();
    clickSelect();
  }
  void toInfRow(uint8_t row) {
    while (menu.infRow != row) clickDown();
  }
};

int main() {
  {
    Sim s;
    s.run(1400, false, false, true);
    check("SELECT held 1.4 s does not open the menu", !s.menu.isOpen());
    s.idle(100);
    s.run(1540, false, false, true);
    check("SELECT held 1.54 s opens the menu", s.menu.isOpen() && s.opened);
    s.idle(100);
    check("releasing after the long press does not act on an item", s.menu.screen == MENU_LIST);
  }
  {
    Sim s;
    for (int i = 0; i < 40; i++) {
      s.run(10, false, false, true);
      s.run(10, false, false, false);
    }
    check("contact bounce under 30 ms is ignored", !s.menu.sel.down && !s.menu.isOpen());
  }
  {
    Sim s;
    s.clickSelect();
    s.clickUp();
    s.clickDown();
    check("short presses on the home screen do nothing", !s.menu.isOpen());
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    check("SELECT on Rate starts editing", s.menu.screen == MENU_EDIT && s.menu.editField == CF_RX);
    s.clickUp();
    s.clickUp();
    check("rate steps by 5", s.menu.editValue == 10);
    check("nothing saved before SELECT", s.saves == 0 && s.cfg.rxMlHr == 0);
    s.clickSelect();
    check("SELECT saves once and returns to the list",
          s.saves == 1 && s.savedField == CF_RX && s.savedValue == 10 && s.cfg.rxMlHr == 10 && s.menu.screen == MENU_LIST);
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.clickUp();
    s.clickDown();
    s.clickSelect();
    check("confirming an unchanged value writes nothing", s.saves == 0);
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.run(2000, true, false, false);
    s.idle(60);
    // Fires at 30 ms, then 530 ms, then every 150 ms: about 11 steps in 2 s.
    check("holding UP repeats", s.menu.editValue >= 45 && s.menu.editValue <= 65);
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.clickUp();
    s.idle(29000);
    check("still open at 29 s", s.menu.isOpen());
    s.idle(1100);
    check("30 s without a press closes the menu without saving",
          !s.menu.isOpen() && s.timedOut && s.saves == 0 && s.cfg.rxMlHr == 0);
  }
  {
    Sim s;
    s.open();
    s.idle(20000);
    s.clickDown();
    s.idle(20000);
    check("a press restarts the 30 s timer", s.menu.isOpen());
  }
  {
    Sim s;
    s.run(40000, false, false, true);
    check("SELECT stuck down opens once, times out, does not reopen", s.opened && s.timedOut && !s.menu.isOpen());
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.run(40000, true, false, false);
    check("UP stuck down cannot hold the menu open", !s.menu.isOpen() && s.saves == 0);
  }
  {
    Sim s;
    s.open();
    s.clickUp();
    check("UP from the first item wraps to Exit", s.menu.selected == ITEM_EXIT);
    s.clickSelect();
    check("SELECT on Exit closes the menu", !s.menu.isOpen() && s.closed && !s.timedOut);
  }
  {
    Sim s;
    s.open();
    for (int i = 0; i < ITEM_FACTORY_DEFAULTS; i++) s.clickDown();
    s.clickSelect();
    check("Factory defaults asks first, with No selected", s.menu.screen == MENU_CONFIRM_DEFAULTS && !s.menu.confirmYes);
    s.clickSelect();
    check("confirming No does nothing", !s.factoryReset && s.menu.screen == MENU_LIST);
    s.clickSelect();
    s.clickUp();
    s.clickSelect();
    check("confirming Yes asks for the reset", s.factoryReset && s.menu.screen == MENU_LIST);
  }
  {
    Sim s;
    s.open();
    for (int i = 0; i < ITEM_SHOW_IP; i++) s.clickDown();
    s.clickSelect();
    check("Show IP opens its screen", s.menu.screen == MENU_SHOW_IP);
    s.clickSelect();
    check("SELECT leaves Show IP", s.menu.screen == MENU_LIST && s.saves == 0);
  }

  // ---- Speaker test and LED test rows
  {
    check("menu order: Show IP, Speaker test, LED test, Factory defaults, Exit",
          ITEM_SHOW_IP + 1 == ITEM_SPEAKER_TEST && ITEM_SPEAKER_TEST + 1 == ITEM_LED_TEST &&
              ITEM_LED_TEST + 1 == ITEM_FACTORY_DEFAULTS && ITEM_FACTORY_DEFAULTS + 1 == ITEM_EXIT && ITEM_COUNT == 14);
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_SPEAKER_TEST) s.clickDown();
    s.clickSelect();
    check("Speaker test asks the sketch to run it once", s.speakerRuns == 1 && s.ledRuns == 0);
    check("  ... and the menu stays on the list, nothing saved, not editing",
          s.menu.screen == MENU_LIST && s.menu.selected == ITEM_SPEAKER_TEST && s.saves == 0 && !s.menu.isEditing() && !s.closed);
    s.clickDown();
    check("DOWN goes on to LED test", s.menu.selected == ITEM_LED_TEST);
    s.clickSelect();
    check("LED test asks the sketch to run it once", s.ledRuns == 1 && s.speakerRuns == 1 && s.menu.screen == MENU_LIST);
    s.clickDown();
    check("then Factory defaults", s.menu.selected == ITEM_FACTORY_DEFAULTS);
  }
  {
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_LED_TEST) s.clickDown();
    s.longSelect();
    check("long SELECT on a test row is Back, it runs nothing", s.closed && s.speakerRuns == 0 && s.ledRuns == 0);
  }
  {
    // The sketch blocks for the length of the test; without keepOpen() the 30 s timer would close the menu.
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_SPEAKER_TEST) s.clickDown();
    s.clickSelect();
    s.now += 31000;
    s.menu.keepOpen(s.now);
    s.idle(200);
    check("keepOpen() after a 31 s test keeps the menu open", s.menu.isOpen() && !s.timedOut);
    Sim t;
    t.open();
    t.now += 31000;
    t.idle(200);
    check("without keepOpen() the same wait times out (why it is needed)", !t.menu.isOpen() && t.timedOut);
  }

  // ---- press model: short on release, long = Back
  {
    Sim s;
    s.open();
    s.run(60, false, false, true);
    check("short SELECT does nothing while still held", s.menu.screen == MENU_LIST);
    s.idle(60);
    check("short SELECT acts on release", s.menu.screen == MENU_EDIT);
  }
  {
    Sim s;
    s.open();
    s.run(1000, false, false, true);
    s.idle(60);
    check("SELECT held 1.0 s is still a short press", s.menu.screen == MENU_EDIT);
  }
  {
    Sim s;
    s.open();
    s.longSelect();
    check("long SELECT on the list goes Home", !s.menu.isOpen() && s.closed && !s.timedOut);
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.clickUp();
    s.clickUp();
    s.run(1540, false, false, true);
    check("long SELECT fires at 1.5 s while held", s.menu.screen == MENU_LIST);
    s.idle(60);
    check("long SELECT discards the edit, release does not act", s.saves == 0 && s.cfg.rxMlHr == 0 && s.menu.screen == MENU_LIST);
  }
  {
    Sim s;
    s.open();
    s.clickSelect();
    s.run(5000, false, false, true);
    s.idle(60);
    check("one long hold goes back one level only", s.menu.screen == MENU_LIST && s.menu.isOpen());
  }
  // ---- scrolling list
  {
    Sim s;
    s.open();
    for (int i = 0; i < 7; i++) s.clickDown();
    check("8th item visible without scrolling", s.menu.selected == 7 && s.menu.top == 0);
    s.clickDown();
    check("9th item scrolls the list by one", s.menu.selected == 8 && s.menu.top == 1);
    for (int i = 0; i < ITEM_EXIT - 8; i++) s.clickDown();
    check("Exit is the last item", s.menu.selected == ITEM_EXIT && s.menu.top == ITEM_COUNT - MENU_VISIBLE_ROWS);
    s.clickDown();
    check("DOWN from Exit wraps to the top", s.menu.selected == ITEM_RATE && s.menu.top == 0);
    s.clickUp();
    check("UP from the top shows the last page", s.menu.selected == ITEM_EXIT && s.menu.top == ITEM_COUNT - MENU_VISIBLE_ROWS);
  }
  {
    Sim s;
    s.open();
    for (uint8_t item : {ITEM_BP}) {
      while (s.menu.selected != item) s.clickDown();
      s.clickSelect();
      bool opened = s.menu.screen == MENU_INFO;
      s.clickSelect();
      check("info screen opens and SELECT returns", opened && s.menu.screen == MENU_LIST && s.menu.selected == item);
    }
    s.clickSelect();
    s.longSelect();
    check("long SELECT leaves an info screen", s.menu.screen == MENU_LIST);
  }
  // ---- Wi-Fi screen (Phase 3)
  {
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_WIFI) s.clickDown();
    s.clickSelect();
    check("Wi-Fi opens its screen and asks for a scan", s.menu.screen == MENU_WIFI && s.wifiOpens == 1 && s.menu.wifiRow == 0);
    s.clickSelect();
    check("with no networks the only row is Scan again", s.wifiRescans == 1 && s.wifiPick == -1);
    s.menu.wifiRows = 9;  // a scan finished with 9 networks
    for (int i = 0; i < 6; i++) s.clickDown();
    check("Wi-Fi list scrolls after 6 rows", s.menu.wifiRow == 6 && s.menu.wifiTop == 1);
    s.clickSelect();
    check("OK on a network picks it", s.wifiPick == 6 && s.menu.screen == MENU_WIFI);
    s.clickDown();
    s.clickDown();
    s.clickDown();
    check("Scan again is the last row", s.menu.wifiRow == 9);
    s.clickDown();
    check("DOWN from Scan again wraps to the first network", s.menu.wifiRow == 0 && s.menu.wifiTop == 0);
    s.clickUp();
    s.menu.wifiRows = 2;  // a rescan found fewer networks
    s.clickSelect();
    check("a shorter list clamps the selection to Scan again", s.menu.wifiRow == 2 && s.wifiRescans == 2);
    s.longSelect();
    check("long SELECT leaves the Wi-Fi screen", s.menu.screen == MENU_LIST && s.menu.selected == ITEM_WIFI);
  }
  // ---- Events screen (Phase 6)
  {
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_EVENTS) s.clickDown();
    s.clickSelect();
    check("Events opens its screen at the newest event", s.menu.screen == MENU_EVENTS && s.menu.eventTop == 0);
    s.clickDown();
    check("a short list does not scroll", s.menu.eventTop == 0);
    s.menu.eventRows = 12;
    for (int i = 0; i < 6; i++) s.clickDown();
    check("12 events scroll down to the last page and stop", s.menu.eventTop == 4);
    for (int i = 0; i < 6; i++) s.clickUp();
    check("...and back up to the top and stop", s.menu.eventTop == 0);
    s.clickSelect();
    check("OK leaves Events", s.menu.screen == MENU_LIST && s.menu.selected == ITEM_EVENTS && !s.menu.isEditing());
    s.clickSelect();
    s.longSelect();
    check("long OK leaves Events", s.menu.screen == MENU_LIST);
  }
  // ---- Vitals toggle (Phase 5)
  {
    Sim s;
    s.open();
    while (s.menu.selected != ITEM_VITALS) s.clickDown();
    s.clickSelect();
    check("Vitals asks first, with No selected", s.menu.screen == MENU_CONFIRM_VITALS && !s.menu.confirmYes && s.menu.isEditing());
    s.clickSelect();
    check("confirming No changes nothing", s.vitalsToggles == 0 && s.menu.screen == MENU_LIST);
    s.clickSelect();
    s.longSelect();
    check("long SELECT cancels the vitals question", s.vitalsToggles == 0 && s.menu.screen == MENU_LIST);
    s.clickSelect();
    s.clickUp();
    s.clickSelect();
    check("confirming Yes toggles vitals once", s.vitalsToggles == 1 && s.menu.screen == MENU_LIST && s.menu.selected == ITEM_VITALS);
  }
  // ---- hold-while-editing (Phase 4)
  {
    Sim s;
    s.open();
    bool list = !s.menu.isEditing();
    s.clickSelect();
    bool edit = s.menu.isEditing();
    s.clickSelect();
    for (int i = 0; i < ITEM_FACTORY_DEFAULTS; i++) s.clickDown();
    s.clickSelect();
    bool confirm = s.menu.isEditing();
    s.clickSelect();
    s.longSelect();
    s.openInfusion();
    bool infScreen = !s.menu.isEditing();
    s.toInfRow(INF_ROW_TOTAL);
    s.clickSelect();
    bool infEdit = s.menu.isEditing();
    s.longSelect();
    s.toInfRow(INF_ROW_RESET);
    s.clickSelect();
    bool reset = s.menu.isEditing();
    check("website changes wait on edit and confirm screens only", list && edit && confirm && infScreen && infEdit && reset);
  }
  // ---- Infusion screen
  {
    Sim s;
    s.openInfusion();
    check("Infusion opens on Start", s.menu.screen == MENU_INFUSION && s.menu.infRow == INF_ROW_RUN);
    s.clickSelect();
    check("Start runs the course", s.runs == 1 && s.inf.state == INF_RUNNING && s.menu.screen == MENU_INFUSION);
    s.idle(5000);
    check("timer counts while running", s.inf.elapsedSec(s.now) == 5);
    s.clickSelect();
    check("second press pauses", s.inf.state == INF_PAUSED);
    s.idle(5000);
    check("timer stops while paused", s.inf.elapsedSec(s.now) == 5);
  }
  {
    Sim s;
    s.openInfusion();
    s.toInfRow(INF_ROW_TOTAL);
    s.clickSelect();
    check("Doses total edits from the course value", s.menu.screen == MENU_INF_EDIT && s.menu.editValue == 1);
    s.clickUp();
    s.clickUp();
    s.clickSelect();
    check("Doses total saved as 3", s.infSaves == 1 && s.inf.dosesTotal == 3 && s.menu.screen == MENU_INFUSION);
    s.toInfRow(INF_ROW_DOSE);
    s.clickSelect();
    s.clickSelect();
    check("Dose done +1 twice", s.doses == 2 && s.inf.dosesDone == 2);
    s.toInfRow(INF_ROW_DONE);
    s.clickSelect();
    for (int i = 0; i < 5; i++) s.clickUp();
    check("Doses done cannot go above the total", s.menu.editValue == 3);
    s.longSelect();
    check("long SELECT discards an Infusion edit", s.menu.screen == MENU_INFUSION && s.inf.dosesDone == 2 && s.infSaves == 1);
  }
  {
    Sim s;
    s.openInfusion();
    s.toInfRow(INF_ROW_VOLUME);
    s.clickSelect();
    check("Dose volume starts at 100 mL", s.menu.editValue == 100);
    s.run(2000, true, false, false);
    s.idle(60);
    bool rose = s.menu.editValue > 150;
    s.clickSelect();
    check("Dose volume steps by 10 with repeat and saves", rose && s.inf.doseVolumeMl == s.menu.editValue && s.inf.doseVolumeMl % 10 == 0);
  }
  {
    Sim s;
    s.openInfusion();
    s.clickSelect();
    s.idle(3000);
    s.toInfRow(INF_ROW_RESET);
    s.clickSelect();
    check("Reset asks first, with No selected", s.menu.screen == MENU_CONFIRM_RESET && !s.menu.confirmYes);
    s.clickSelect();
    check("confirming No keeps the course", s.resets == 0 && s.inf.state == INF_RUNNING && s.menu.screen == MENU_INFUSION);
    s.clickSelect();
    s.longSelect();
    check("long SELECT cancels Reset", s.resets == 0 && s.menu.screen == MENU_INFUSION);
    s.clickSelect();
    s.clickDown();
    s.clickSelect();
    check("confirming Yes resets the course", s.resets == 1 && s.inf.state == INF_IDLE && s.inf.elapsedSec(s.now) == 0);
  }
  {
    Sim s;
    s.openInfusion();
    s.toInfRow(INF_ROW_BACK);
    s.clickSelect();
    check("Back returns to the list on Infusion", s.menu.screen == MENU_LIST && s.menu.selected == ITEM_INFUSION);
    s.clickSelect();
    s.longSelect();
    check("long SELECT leaves the Infusion screen", s.menu.screen == MENU_LIST);
  }
  {
    Sim s;
    s.openInfusion();
    s.clickSelect();
    s.idle(31000);
    check("Infusion screen times out to Home, course keeps running", !s.menu.isOpen() && s.timedOut && s.inf.state == INF_RUNNING);
  }

  check("rate stays in 0..999", menuStepValue(CF_RX, 0, false) == 0 && menuStepValue(CF_RX, 995, true) == 999 && menuStepValue(CF_RX, 999, true) == 999);
  check("rate steps back from 999 onto the grid", menuStepValue(CF_RX, 999, false) == 995);
  check("tolerance stays in 5..80", menuStepValue(CF_DEV, 5, false) == 5 && menuStepValue(CF_DEV, 80, true) == 80);
  check("low volume steps by 1 in 1..50", menuStepValue(CF_LOW, 1, false) == 1 && menuStepValue(CF_LOW, 10, true) == 11 && menuStepValue(CF_LOW, 50, true) == 50);
  check("bottle steps by 50 in 50..5000", menuStepValue(CF_VOLUME, 50, false) == 50 && menuStepValue(CF_VOLUME, 100, true) == 150 && menuStepValue(CF_VOLUME, 5000, true) == 5000);
  check("a calibrated bottle of 99 mL lands on the grid", menuStepValue(CF_VOLUME, 99, true) == 100 && menuStepValue(CF_VOLUME, 99, false) == 50);

  check("dose volume stays in 1..2000 on a 10 grid", menuStepInf(IF_DOSE_ML, Infusion(), 1, true) == 10 && menuStepInf(IF_DOSE_ML, Infusion(), 10, false) == 1 && menuStepInf(IF_DOSE_ML, Infusion(), 2000, true) == 2000);
  check("menuScrollTop keeps the selection visible", menuScrollTop(0, 3, 12, 8) == 0 && menuScrollTop(0, 9, 12, 8) == 2 && menuScrollTop(4, 2, 12, 8) == 2 && menuScrollTop(3, 2, 5, 8) == 0);

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
