#pragma once
/*
 * The infusion course in NVS, namespace "vfinf", one fixed-size blob (see
 * InfusionBlob in infusion.h). Saved on every change and every 30 s while running.
 */
#include <Preferences.h>
#include <nvs.h>
#include "infusion.h"

static const char *const INF_NAMESPACE = "vfinf";
static const char *const INF_KEY = "course";

// Always leaves inf valid. Returns false when a stored record was unreadable or
// invalid (inf keeps its defaults); a unit with nothing stored returns true.
inline bool infusionLoad(Infusion &inf) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open(INF_NAMESPACE, NVS_READONLY, &handle);
  if (err == ESP_ERR_NVS_NOT_FOUND) return true;
  if (err != ESP_OK) return false;
  nvs_close(handle);

  Preferences p;
  if (!p.begin(INF_NAMESPACE, true)) return false;
  bool ok = true;
  if (p.isKey(INF_KEY)) {
    InfusionBlob b = {};
    ok = p.getBytesLength(INF_KEY) == sizeof(b) && p.getBytes(INF_KEY, &b, sizeof(b)) == sizeof(b) && infFromBlob(b, inf);
  }
  p.end();
  return ok;
}

inline bool infusionSave(const Infusion &inf, uint32_t now) {
  InfusionBlob b = infToBlob(inf, now);
  Preferences p;
  if (!p.begin(INF_NAMESPACE, false)) return false;
  bool ok = p.putBytes(INF_KEY, &b, sizeof(b)) == sizeof(b);
  p.end();
  return ok;
}
