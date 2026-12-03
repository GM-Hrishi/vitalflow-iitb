#pragma once
/*
 * Settings menu logic: buttons, navigation, value stepping and the timeout. A
 * non-blocking state machine with no Arduino calls, so tests/menu_test.cpp can
 * run it on a PC. loop() feeds it raw button levels; the sketch draws the screens
 * and does the saving.
 *
 * Only a press starts the 30 s timer again, not a held-key repeat, so a stuck
 * button cannot hold the menu open and hide the home screen.
 */
#include <stdint.h>
#include "rules.h"

const uint32_t MENU_DEBOUNCE_MS = 30;
const uint32_t MENU_LONG_PRESS_MS = 1500;
const uint32_t MENU_TIMEOUT_MS = 30000;
const uint32_t MENU_REPEAT_DELAY_MS = 500;
const uint32_t MENU_REPEAT_EVERY_MS = 150;

enum MenuScreen : uint8_t { MENU_CLOSED, MENU_LIST, MENU_EDIT, MENU_SHOW_IP, MENU_CONFIRM_DEFAULTS };

enum MenuItem : uint8_t {
  ITEM_RATE,
  ITEM_TOLERANCE,
  ITEM_LOW_VOLUME,
  ITEM_BOTTLE,
  ITEM_SHOW_IP,
  ITEM_FACTORY_DEFAULTS,
  ITEM_EXIT,
  ITEM_COUNT
};

inline bool menuItemField(uint8_t item, ConfigField &f) {
  switch (item) {
    case ITEM_RATE: f = CF_RX; return true;
    case ITEM_TOLERANCE: f = CF_DEV; return true;
    case ITEM_LOW_VOLUME: f = CF_LOW; return true;
    case ITEM_BOTTLE: f = CF_VOLUME; return true;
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

// One step up or down, landing on a multiple of the step, kept inside the limits.
inline uint16_t menuStepValue(ConfigField f, uint16_t value, bool up) {
  const int32_t step = menuFieldStep(f);
  int32_t next = up ? (value / step + 1) * step : (value % step ? value / step * step : value - step);
  uint16_t lo, hi;
  configLimits(f, lo, hi);
  if (next < lo) next = lo;
  if (next > hi) next = hi;
  return (uint16_t)next;
}

struct MenuButton {
  bool raw = false, down = false, pressed = false;
  uint32_t changedMs = 0, pressedMs = 0, nextRepeatMs = 0;

  void update(bool level, uint32_t now) {
    pressed = false;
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
  bool saveField = false;     // the user confirmed a changed value
  ConfigField field = CF_RX;
  uint16_t value = 0;
  bool factoryReset = false;  // the user confirmed Factory defaults
};

struct MenuEngine {
  MenuButton up, down, sel;
  MenuScreen screen = MENU_CLOSED;
  uint8_t selected = 0;
  uint16_t editValue = 0;
  ConfigField editField = CF_RX;
  bool confirmYes = false;
  bool longPressArmed = false;
  uint32_t lastPressMs = 0;

  bool isOpen() const { return screen != MENU_CLOSED; }

  void tick(uint32_t now, bool upLevel, bool downLevel, bool selectLevel, const Config &live, MenuOutput &out) {
    up.update(upLevel, now);
    down.update(downLevel, now);
    sel.update(selectLevel, now);

    if (screen == MENU_CLOSED) {
      if (sel.pressed) longPressArmed = true;
      if (!sel.down) longPressArmed = false;
      if (longPressArmed && now - sel.pressedMs >= MENU_LONG_PRESS_MS) {
        longPressArmed = false;
        screen = MENU_LIST;
        selected = ITEM_RATE;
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

    switch (screen) {
      case MENU_LIST: tickList(live, out); break;
      case MENU_EDIT: tickEdit(now, live, out); break;
      case MENU_SHOW_IP:
        if (sel.pressed) showList(out);
        break;
      case MENU_CONFIRM_DEFAULTS:
        if (up.pressed || down.pressed) {
          confirmYes = !confirmYes;
          out.changed = true;
        }
        if (sel.pressed) {
          out.factoryReset = confirmYes;
          showList(out);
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

  void tickList(const Config &live, MenuOutput &out) {
    if (up.pressed) {
      selected = (selected + ITEM_COUNT - 1) % ITEM_COUNT;
      out.changed = true;
    }
    if (down.pressed) {
      selected = (selected + 1) % ITEM_COUNT;
      out.changed = true;
    }
    if (!sel.pressed) return;
    out.changed = true;
    if (menuItemField(selected, editField)) {
      editValue = configGet(live, editField);
      screen = MENU_EDIT;
    } else if (selected == ITEM_SHOW_IP) {
      screen = MENU_SHOW_IP;
    } else if (selected == ITEM_FACTORY_DEFAULTS) {
      confirmYes = false;
      screen = MENU_CONFIRM_DEFAULTS;
    } else {
      screen = MENU_CLOSED;
      out.closed = true;
    }
  }

  void tickEdit(uint32_t now, const Config &live, MenuOutput &out) {
    if (up.pressedOrRepeat(now)) {
      editValue = menuStepValue(editField, editValue, true);
      out.changed = true;
    }
    if (down.pressedOrRepeat(now)) {
      editValue = menuStepValue(editField, editValue, false);
      out.changed = true;
    }
    if (sel.pressed) {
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
};
