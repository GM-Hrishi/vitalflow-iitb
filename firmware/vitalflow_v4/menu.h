#pragma once
/*
 * Settings menu logic: buttons, navigation, value stepping and the timeout. A
 * non-blocking state machine with no Arduino calls, so tests/menu_test.cpp can
 * run it on a PC. loop() feeds it raw button levels; the sketch draws the screens
 * and does the saving.
 *
 * SELECT (OK): a short press acts on release (under 1.5 s). Held 1.5 s it fires
 * at once as a long press: on the home screen it opens the menu, inside the menu
 * it is Back (an open edit is discarded). A press used as a long press never also
 * acts on release.
 *
 * Only a press starts the 30 s timer again, not a held-key repeat, so a stuck
 * button cannot hold the menu open and hide the home screen.
 */
#include <stdint.h>
#include "rules.h"
#include "infusion.h"

const uint32_t MENU_DEBOUNCE_MS = 30;
const uint32_t MENU_LONG_PRESS_MS = 1500;
const uint32_t MENU_TIMEOUT_MS = 30000;
const uint32_t MENU_REPEAT_DELAY_MS = 500;
const uint32_t MENU_REPEAT_EVERY_MS = 150;
const uint8_t MENU_VISIBLE_ROWS = 8;
const uint8_t WIFI_VISIBLE_ROWS = 6;  // under two status lines

enum MenuScreen : uint8_t {
  MENU_CLOSED,
  MENU_LIST,
  MENU_EDIT,
  MENU_SHOW_IP,
  MENU_CONFIRM_DEFAULTS,
  MENU_INFUSION,       // the Infusion screen (rows below)
  MENU_INF_EDIT,       // editing one Infusion value
  MENU_CONFIRM_RESET,  // "Reset infusion course?"
  MENU_INFO,           // BP estimate: read-only for now
  MENU_WIFI,           // scanned networks, then "Scan again"
  MENU_CONFIRM_VITALS, // "Turn vitals off/on?"
  MENU_EVENTS          // the last unusual flow events, newest first
};

enum MenuItem : uint8_t {
  ITEM_RATE,
  ITEM_TOLERANCE,
  ITEM_LOW_VOLUME,
  ITEM_BOTTLE,
  ITEM_INFUSION,
  ITEM_WIFI,
  ITEM_VITALS,
  ITEM_BP,
  ITEM_EVENTS,
  ITEM_SHOW_IP,
  ITEM_SPEAKER_TEST,
  ITEM_LED_TEST,
  ITEM_FACTORY_DEFAULTS,
  ITEM_EXIT,
  ITEM_COUNT
};

// Rows of the Infusion screen, under one status line.
enum InfRow : uint8_t {
  INF_ROW_RUN,     // Start / Pause / Resume
  INF_ROW_DOSE,    // Dose done +1
  INF_ROW_VOLUME,
  INF_ROW_DONE,
  INF_ROW_TOTAL,
  INF_ROW_RESET,
  INF_ROW_BACK,
  INF_ROW_COUNT
};

enum InfAction : uint8_t { INF_ACT_NONE, INF_ACT_RUN, INF_ACT_DOSE, INF_ACT_RESET };

// A hardware test picked from the list. The sketch runs it (it blocks for a while), then calls keepOpen().
enum MenuTest : uint8_t { MT_NONE, MT_SPEAKER, MT_LED };

inline bool menuItemField(uint8_t item, ConfigField &f) {
  switch (item) {
    case ITEM_RATE: f = CF_RX; return true;
    case ITEM_TOLERANCE: f = CF_DEV; return true;
    case ITEM_LOW_VOLUME: f = CF_LOW; return true;
    case ITEM_BOTTLE: f = CF_VOLUME; return true;
    default: return false;
  }
}

inline bool infRowField(uint8_t row, InfField &f) {
  switch (row) {
    case INF_ROW_VOLUME: f = IF_DOSE_ML; return true;
    case INF_ROW_DONE: f = IF_DOSES_DONE; return true;
    case INF_ROW_TOTAL: f = IF_DOSES_TOTAL; return true;
    default: return false;
  }
}

inline uint16_t menuFieldStep(ConfigField f) {
  switch (f) {
    case CF_RX: return 5;
    case CF_DEV: return 5;
    case CF_LOW: return 1;
    default: return 50;
  }
}

// One step up or down, landing on a multiple of the step, kept inside lo..hi.
inline uint16_t menuStep(uint16_t value, uint16_t stepSize, uint16_t lo, uint16_t hi, bool up) {
  const int32_t step = stepSize;
  int32_t next = up ? (value / step + 1) * step : (value % step ? value / step * step : value - step);
  if (next < lo) next = lo;
  if (next > hi) next = hi;
  return (uint16_t)next;
}

inline uint16_t menuStepValue(ConfigField f, uint16_t value, bool up) {
  uint16_t lo, hi;
  configLimits(f, lo, hi);
  return menuStep(value, menuFieldStep(f), lo, hi, up);
}

inline uint16_t menuStepInf(InfField f, const Infusion &inf, uint16_t value, bool up) {
  uint16_t lo, hi;
  infFieldLimits(f, inf, lo, hi);
  return menuStep(value, infFieldStep(f), lo, hi, up);
}

// First visible list row that keeps `selected` on screen, moving as little as possible.
inline uint8_t menuScrollTop(uint8_t top, uint8_t selected, uint8_t count, uint8_t visible) {
  if (count <= visible) return 0;
  if (selected < top) return selected;
  if (selected >= top + visible) return selected - visible + 1;
  return top;
}

struct MenuButton {
  bool raw = false, down = false, pressed = false, released = false;
  uint32_t changedMs = 0, pressedMs = 0, nextRepeatMs = 0;

  void update(bool level, uint32_t now) {
    pressed = released = false;
    if (level != raw) {
      raw = level;
      changedMs = now;
    }
    if (now - changedMs >= MENU_DEBOUNCE_MS && down != raw) {
      down = raw;
      if (down) {
        pressed = true;
        pressedMs = now;
        nextRepeatMs = now + MENU_REPEAT_DELAY_MS;
      } else {
        released = true;
      }
    }
  }

  // True on the press, then repeatedly while it is held.
  bool pressedOrRepeat(uint32_t now) {
    if (pressed) return true;
    if (down && (int32_t)(now - nextRepeatMs) >= 0) {
      nextRepeatMs = now + MENU_REPEAT_EVERY_MS;
      return true;
    }
    return false;
  }
};

struct MenuOutput {
  bool opened = false;
  bool closed = false;
  bool timedOut = false;
  bool changed = false;       // something on screen needs drawing
  bool saveField = false;     // the user confirmed a changed setting
  ConfigField field = CF_RX;
  uint16_t value = 0;
  bool factoryReset = false;  // the user confirmed Factory defaults
  InfAction infAction = INF_ACT_NONE;  // the user pressed an Infusion action
  bool infSave = false;       // the user confirmed a changed Infusion value
  InfField infField = IF_DOSE_ML;
  uint16_t infValue = 0;
  bool wifiOpened = false;    // the Wi-Fi screen opened: start a scan
  int8_t wifiPick = -1;       // the user picked this network row
  bool wifiRescan = false;    // the user picked "Scan again"
  bool toggleVitals = false;  // the user confirmed switching vitals off or on
  MenuTest runTest = MT_NONE; // the user picked Speaker test or LED test
};

struct MenuEngine {
  MenuButton up, down, sel;
  MenuScreen screen = MENU_CLOSED;
  uint8_t selected = 0;
  uint8_t top = 0;            // first visible list row
  uint8_t infRow = 0;         // selected row on the Infusion screen
  uint8_t wifiRows = 0;       // networks on the Wi-Fi screen; set by the sketch before tick()
  uint8_t wifiRow = 0;        // selected row; wifiRows = "Scan again"
  uint8_t wifiTop = 0;
  uint8_t eventRows = 0;      // events on the Events screen; set by the sketch before tick()
  uint8_t eventTop = 0;       // first visible event
  uint16_t editValue = 0;
  ConfigField editField = CF_RX;
  InfField editInfField = IF_DOSE_ML;
  bool confirmYes = false;
  bool longUsed = false;      // the current SELECT press already fired as a long press
  uint32_t lastPressMs = 0;

  bool isOpen() const { return screen != MENU_CLOSED; }
  // After a blocking test: restart the 30 s timer, or the menu would time out at once.
  void keepOpen(uint32_t now) { lastPressMs = now; }
  // A value or a yes/no is being chosen: website changes wait until it closes.
  bool isEditing() const {
    return screen == MENU_EDIT || screen == MENU_INF_EDIT || screen == MENU_CONFIRM_DEFAULTS ||
           screen == MENU_CONFIRM_RESET || screen == MENU_CONFIRM_VITALS;
  }

  void tick(uint32_t now, bool upLevel, bool downLevel, bool selectLevel, const Config &live, MenuOutput &out,
            const Infusion *inf = nullptr) {
    static const Infusion NO_INFUSION;
    const Infusion &course = inf ? *inf : NO_INFUSION;
    up.update(upLevel, now);
    down.update(downLevel, now);
    sel.update(selectLevel, now);

    if (sel.pressed) longUsed = false;
    bool selLong = false, selShort = false;
    if (sel.down && !longUsed && now - sel.pressedMs >= MENU_LONG_PRESS_MS) {
      selLong = true;
      longUsed = true;
    }
    if (sel.released && !longUsed) selShort = true;

    if (screen == MENU_CLOSED) {
      if (selLong) {
        screen = MENU_LIST;
        selected = ITEM_RATE;
        top = 0;
        lastPressMs = now;
        out.opened = true;
        out.changed = true;
      }
      return;
    }

    if (up.pressed || down.pressed || sel.pressed) lastPressMs = now;
    if (now - lastPressMs >= MENU_TIMEOUT_MS) {
      // Any value still being edited is simply dropped: nothing is saved.
      screen = MENU_CLOSED;
      out.closed = true;
      out.timedOut = true;
      return;
    }

    if (selLong) {
      back(out);
      return;
    }

    switch (screen) {
      case MENU_LIST: tickList(selShort, live, out); break;
      case MENU_EDIT: tickEdit(now, selShort, live, out); break;
      case MENU_SHOW_IP:
      case MENU_INFO:
        if (selShort) showList(out);
        break;
      case MENU_CONFIRM_DEFAULTS:
        if (up.pressed || down.pressed) {
          confirmYes = !confirmYes;
          out.changed = true;
        }
        if (selShort) {
          out.factoryReset = confirmYes;
          showList(out);
        }
        break;
      case MENU_INFUSION: tickInfusion(selShort, course, out); break;
      case MENU_WIFI: tickWifi(selShort, out); break;
      case MENU_EVENTS:
        // UP/DOWN scroll the list; OK goes back.
        if (up.pressed && eventTop > 0) {
          eventTop--;
          out.changed = true;
        }
        if (down.pressed && eventTop + MENU_VISIBLE_ROWS < eventRows) {
          eventTop++;
          out.changed = true;
        }
        if (selShort) showList(out);
        break;
      case MENU_INF_EDIT: tickInfEdit(now, selShort, course, out); break;
      case MENU_CONFIRM_VITALS:
        if (up.pressed || down.pressed) {
          confirmYes = !confirmYes;
          out.changed = true;
        }
        if (selShort) {
          out.toggleVitals = confirmYes;
          showList(out);
        }
        break;
      case MENU_CONFIRM_RESET:
        if (up.pressed || down.pressed) {
          confirmYes = !confirmYes;
          out.changed = true;
        }
        if (selShort) {
          if (confirmYes) out.infAction = INF_ACT_RESET;
          screen = MENU_INFUSION;
          out.changed = true;
        }
        break;
      default: break;
    }
  }

 private:
  void showList(MenuOutput &out) {
    screen = MENU_LIST;
    out.changed = true;
  }

  // Long SELECT: one level up, dropping any value being edited.
  void back(MenuOutput &out) {
    out.changed = true;
    switch (screen) {
      case MENU_LIST:
        screen = MENU_CLOSED;
        out.closed = true;
        break;
      case MENU_INF_EDIT:
      case MENU_CONFIRM_RESET: screen = MENU_INFUSION; break;
      default: screen = MENU_LIST; break;
    }
  }

  void tickList(bool selShort, const Config &live, MenuOutput &out) {
    if (up.pressed) {
      selected = (selected + ITEM_COUNT - 1) % ITEM_COUNT;
      out.changed = true;
    }
    if (down.pressed) {
      selected = (selected + 1) % ITEM_COUNT;
      out.changed = true;
    }
    top = menuScrollTop(top, selected, ITEM_COUNT, MENU_VISIBLE_ROWS);
    if (!selShort) return;
    out.changed = true;
    if (menuItemField(selected, editField)) {
      editValue = configGet(live, editField);
      screen = MENU_EDIT;
    } else if (selected == ITEM_INFUSION) {
      infRow = INF_ROW_RUN;
      screen = MENU_INFUSION;
    } else if (selected == ITEM_WIFI) {
      wifiRow = wifiTop = 0;
      screen = MENU_WIFI;
      out.wifiOpened = true;
    } else if (selected == ITEM_VITALS) {
      confirmYes = false;  // switching vitals off stops their alarms: ask first, No selected
      screen = MENU_CONFIRM_VITALS;
    } else if (selected == ITEM_EVENTS) {
      eventTop = 0;
      screen = MENU_EVENTS;
    } else if (selected == ITEM_BP) {
      screen = MENU_INFO;
    } else if (selected == ITEM_SHOW_IP) {
      screen = MENU_SHOW_IP;
    } else if (selected == ITEM_SPEAKER_TEST) {
      out.runTest = MT_SPEAKER;  // stays on the list; the sketch runs it
    } else if (selected == ITEM_LED_TEST) {
      out.runTest = MT_LED;
    } else if (selected == ITEM_FACTORY_DEFAULTS) {
      confirmYes = false;
      screen = MENU_CONFIRM_DEFAULTS;
    } else {
      screen = MENU_CLOSED;
      out.closed = true;
    }
  }

  void tickEdit(uint32_t now, bool selShort, const Config &live, MenuOutput &out) {
    if (up.pressedOrRepeat(now)) {
      editValue = menuStepValue(editField, editValue, true);
      out.changed = true;
    }
    if (down.pressedOrRepeat(now)) {
      editValue = menuStepValue(editField, editValue, false);
      out.changed = true;
    }
    if (selShort) {
      // An unchanged value writes nothing, which saves flash and keeps the bottle
      // size following the calibration until someone really picks one.
      if (editValue != configGet(live, editField)) {
        out.saveField = true;
        out.field = editField;
        out.value = editValue;
      }
      showList(out);
    }
  }

  void tickInfusion(bool selShort, const Infusion &course, MenuOutput &out) {
    if (up.pressed) {
      infRow = (infRow + INF_ROW_COUNT - 1) % INF_ROW_COUNT;
      out.changed = true;
    }
    if (down.pressed) {
      infRow = (infRow + 1) % INF_ROW_COUNT;
      out.changed = true;
    }
    if (!selShort) return;
    out.changed = true;
    if (infRowField(infRow, editInfField)) {
      editValue = infFieldGet(course, editInfField);
      screen = MENU_INF_EDIT;
    } else if (infRow == INF_ROW_RUN) {
      out.infAction = INF_ACT_RUN;
    } else if (infRow == INF_ROW_DOSE) {
      out.infAction = INF_ACT_DOSE;
    } else if (infRow == INF_ROW_RESET) {
      confirmYes = false;
      screen = MENU_CONFIRM_RESET;
    } else {
      showList(out);
    }
  }

  void tickWifi(bool selShort, MenuOutput &out) {
    const uint8_t rows = wifiRows + 1;  // the networks, then "Scan again"
    if (wifiRow >= rows) wifiRow = rows - 1;  // a new scan can shorten the list
    if (up.pressed) {
      wifiRow = (wifiRow + rows - 1) % rows;
      out.changed = true;
    }
    if (down.pressed) {
      wifiRow = (wifiRow + 1) % rows;
      out.changed = true;
    }
    wifiTop = menuScrollTop(wifiTop, wifiRow, rows, WIFI_VISIBLE_ROWS);
    if (!selShort) return;
    out.changed = true;
    if (wifiRow < wifiRows) out.wifiPick = (int8_t)wifiRow;
    else out.wifiRescan = true;
  }

  void tickInfEdit(uint32_t now, bool selShort, const Infusion &course, MenuOutput &out) {
    if (up.pressedOrRepeat(now)) {
      editValue = menuStepInf(editInfField, course, editValue, true);
      out.changed = true;
    }
    if (down.pressedOrRepeat(now)) {
      editValue = menuStepInf(editInfField, course, editValue, false);
      out.changed = true;
    }
    if (selShort) {
      if (editValue != infFieldGet(course, editInfField)) {
        out.infSave = true;
        out.infField = editInfField;
        out.infValue = editValue;
      }
      screen = MENU_INFUSION;
      out.changed = true;
    }
  }
};
