#pragma once
/*
 * Choosing a Wi-Fi network: pure C++ with no Arduino calls, so
 * tests/wifi_select_test.cpp can run it on a PC. netTask does the scanning and
 * connecting; this only decides.
 *
 * Saved networks come from secrets.h (WIFI_NETS, up to 6). The unit joins a
 * saved network on its own; an open network that is not saved can be joined
 * only by picking it on the Wi-Fi screen. A secured network that is not saved
 * cannot be joined at all (no on-screen keyboard). WPA2-Enterprise: out of scope.
 */
#include <stdint.h>
#include <string.h>

struct WifiNet { const char *ssid; const char *password; };  // password "" = open network

const uint8_t WIFI_LIST_MAX = 16;  // networks kept from one scan

struct WifiEntry {
  char ssid[33];
  int16_t rssi;     // dBm
  bool secured;
  int8_t saved;     // index in WIFI_NETS, or -1
};

inline int8_t wifiSavedIndex(const char *ssid, const WifiNet *saved, uint8_t nSaved) {
  if (!ssid || !ssid[0]) return -1;
  for (uint8_t i = 0; i < nSaved; i++) {
    if (saved[i].ssid && strcmp(saved[i].ssid, ssid) == 0) return (int8_t)i;
  }
  return -1;
}

// 1..4 bars.
inline uint8_t wifiBars(int16_t rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  return 1;
}

// Builds the display list from raw scan results: hidden networks dropped, one
// row per SSID (the strongest access point), saved networks first, then by
// signal. Returns the number of rows (at most WIFI_LIST_MAX).
inline uint8_t wifiBuildList(const WifiEntry *scan, uint8_t nScan, const WifiNet *saved, uint8_t nSaved,
                             WifiEntry *out) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < nScan; i++) {
    if (!scan[i].ssid[0]) continue;
    int dup = -1;
    for (uint8_t j = 0; j < n; j++) {
      if (strcmp(out[j].ssid, scan[i].ssid) == 0) dup = j;
    }
    WifiEntry e = scan[i];
    e.ssid[32] = 0;
    e.saved = wifiSavedIndex(e.ssid, saved, nSaved);
    if (dup >= 0) {
      if (e.rssi > out[dup].rssi) out[dup] = e;
      continue;
    }
    if (n < WIFI_LIST_MAX) {
      out[n++] = e;
    } else {
      // Full: a saved or stronger network replaces the weakest unsaved row.
      int weakest = -1;
      for (uint8_t j = 0; j < n; j++) {
        if (out[j].saved < 0 && (weakest < 0 || out[j].rssi < out[weakest].rssi)) weakest = j;
      }
      if (weakest >= 0 && (e.saved >= 0 || e.rssi > out[weakest].rssi)) out[weakest] = e;
    }
  }
  // Insertion sort: saved first, then strongest first.
  for (uint8_t i = 1; i < n; i++) {
    WifiEntry v = out[i];
    int j = i - 1;
    while (j >= 0 && ((out[j].saved < 0 && v.saved >= 0) ||
                      ((out[j].saved < 0) == (v.saved < 0) && out[j].rssi < v.rssi))) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = v;
  }
  return n;
}

// The network to join on its own: `prefer` (the last good or the manually
// picked SSID) if it is in the list and joinable, else the strongest saved one.
// Returns the row index in `list`, or -1 when no saved network is in range.
inline int wifiPickAuto(const WifiEntry *list, uint8_t n, const char *prefer) {
  int best = -1;
  for (uint8_t i = 0; i < n; i++) {
    if (prefer && prefer[0] && strcmp(list[i].ssid, prefer) == 0 && (list[i].saved >= 0 || !list[i].secured)) {
      return i;
    }
    if (list[i].saved >= 0 && (best < 0 || list[i].rssi > list[best].rssi)) best = i;
  }
  return best;
}

// Can this row be joined from the Wi-Fi screen?
inline bool wifiCanJoin(const WifiEntry &e) { return e.saved >= 0 || !e.secured; }
