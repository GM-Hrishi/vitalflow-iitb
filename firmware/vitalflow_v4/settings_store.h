#pragma once
/*
 * Device-owned settings in NVS, namespace "vitalflow". Only the TFT menu changes
 * them, and only on a confirmed edit, so flash wear stays low.
 *
 * A unit with nothing stored loads the defaults and behaves like v3. A read
 * failure or an out-of-range stored value falls back to the default for that
 * field and raises a warning flag, so the alarms always have valid limits.
 */
#include <Preferences.h>
#include <nvs.h>
#include "rules.h"

static const char *const CFG_NAMESPACE = "vitalflow";

inline const char *configKey(ConfigField f) {
  switch (f) {
    case CF_RX: return "rxMlHr";
    case CF_DEV: return "devPct";
    case CF_LOW: return "lowPct";
    default: return "volumeMl";
  }
}

// Always leaves cfg valid. Returns false when the on-screen warning should show.
inline bool configLoad(Config &cfg) {
  cfg = configDefaults();

  // Preferences::begin() in read-only mode also fails when the namespace was
  // never created, which is the normal empty-NVS case. Ask NVS directly, so that
  // case reads as defaults with no warning and nothing is written.
  nvs_handle_t handle;
  esp_err_t err = nvs_open(CFG_NAMESPACE, NVS_READONLY, &handle);
  if (err == ESP_ERR_NVS_NOT_FOUND) return true;
  if (err != ESP_OK) return false;
  nvs_close(handle);

  Preferences p;
  if (!p.begin(CFG_NAMESPACE, true)) return false;
  bool ok = true;
  static const ConfigField FIELDS[] = {CF_RX, CF_DEV, CF_LOW, CF_VOLUME};
  for (ConfigField f : FIELDS) {
    const char *key = configKey(f);
    if (!p.isKey(key)) continue;  // never changed: keep the default
    // UINT32_MAX can never pass the range check, so a failed read counts as invalid.
    uint32_t stored = p.getUInt(key, UINT32_MAX);
    if (stored > 0xFFFF || !configSet(cfg, f, (int32_t)stored)) ok = false;
  }
  p.end();
  return ok;
}

inline bool configSaveField(ConfigField f, uint16_t value) {
  Preferences p;
  if (!p.begin(CFG_NAMESPACE, false)) return false;
  bool ok = p.putUInt(configKey(f), value) == sizeof(uint32_t);
  p.end();
  return ok;
}

// Touches only this namespace: calibration (dtcfg), the patient baseline (dtml)
// and the offline log (dtlog) are kept.
inline bool configFactoryReset() {
  Preferences p;
  if (!p.begin(CFG_NAMESPACE, false)) return false;
  bool ok = p.clear();
  p.end();
  return ok;
}
