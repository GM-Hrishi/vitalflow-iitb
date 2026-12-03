// PC test for menu.h, drives it the way loop() does with simulated button levels.
// From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o menu_test menu_test.cpp && ./menu_test
#include <cstdio>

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
  bool opened = false, closed = false, timedOut = false, factoryReset = false;
  int saves = 0;
  ConfigField savedField = CF_RX;
  uint16_t savedValue = 0;

  void run(uint32_t ms, bool up, bool down, bool select) {
    for (uint32_t t = 0; t < ms; t += 5, now += 5) {
      MenuOutput out;
      menu.tick(now, up, down, select, cfg, out);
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
    }
  }
  void idle(uint32_t ms) { run(ms, false, false, false); }
  void clickUp() { run(60, true, false, false); idle(60); }
  void clickDown() { run(60, false, true, false); idle(60); }
  void clickSelect() { run(60, false, false, true); idle(60); }
  void open() { run(1600, false, false, true); idle(60); }
  void clear() { opened = closed = timedOut = factoryReset = false; saves = 0; }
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

  check("rate stays in 0..999", menuStepValue(CF_RX, 0, false) == 0 && menuStepValue(CF_RX, 995, true) == 999 && menuStepValue(CF_RX, 999, true) == 999);
  check("rate steps back from 999 onto the grid", menuStepValue(CF_RX, 999, false) == 995);
  check("tolerance stays in 5..80", menuStepValue(CF_DEV, 5, false) == 5 && menuStepValue(CF_DEV, 80, true) == 80);
  check("low volume steps by 1 in 1..50", menuStepValue(CF_LOW, 1, false) == 1 && menuStepValue(CF_LOW, 10, true) == 11 && menuStepValue(CF_LOW, 50, true) == 50);
  check("bottle steps by 50 in 50..5000", menuStepValue(CF_VOLUME, 50, false) == 50 && menuStepValue(CF_VOLUME, 100, true) == 150 && menuStepValue(CF_VOLUME, 5000, true) == 5000);
  check("a calibrated bottle of 99 mL lands on the grid", menuStepValue(CF_VOLUME, 99, true) == 100 && menuStepValue(CF_VOLUME, 99, false) == 50);

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
