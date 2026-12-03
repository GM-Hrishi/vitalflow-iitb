// PC test for wifi_select.h. From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o wifi_select_test wifi_select_test.cpp && ./wifi_select_test
#include <cstdio>
#include <cstring>

#include "../wifi_select.h"

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

static WifiEntry net(const char *ssid, int16_t rssi, bool secured) {
  WifiEntry e = {};
  std::strncpy(e.ssid, ssid, 32);
  e.rssi = rssi;
  e.secured = secured;
  e.saved = -1;
  return e;
}

static const WifiNet SAVED[] = {{"Ward-5", "pw1"}, {"Phone", "pw2"}, {"OpenLab", ""}};
static const uint8_t NSAVED = 3;

int main() {
  check("saved index", wifiSavedIndex("Phone", SAVED, NSAVED) == 1 && wifiSavedIndex("phone", SAVED, NSAVED) == -1 &&
                           wifiSavedIndex("", SAVED, NSAVED) == -1 && wifiSavedIndex(nullptr, SAVED, NSAVED) == -1);
  check("bars: 4 levels at -55/-65/-75",
        wifiBars(-40) == 4 && wifiBars(-55) == 4 && wifiBars(-56) == 3 && wifiBars(-65) == 3 && wifiBars(-66) == 2 &&
            wifiBars(-75) == 2 && wifiBars(-76) == 1 && wifiBars(-100) == 1);
  {
    WifiEntry scan[] = {net("Cafe", -40, true), net("Phone", -70, true), net("", -30, true), net("Ward-5", -80, true),
                        net("Free", -50, false), net("Ward-5", -60, true)};
    WifiEntry list[WIFI_LIST_MAX];
    uint8_t n = wifiBuildList(scan, 6, SAVED, NSAVED, list);
    check("hidden dropped, duplicate SSID merged", n == 4);
    check("saved first, then by signal",
          std::strcmp(list[0].ssid, "Ward-5") == 0 && std::strcmp(list[1].ssid, "Phone") == 0 &&
              std::strcmp(list[2].ssid, "Cafe") == 0 && std::strcmp(list[3].ssid, "Free") == 0);
    check("duplicate keeps the strongest access point", list[0].rssi == -60 && list[0].saved == 0);
    check("auto pick = strongest saved", wifiPickAuto(list, n, nullptr) == 0);
    check("auto pick prefers the last good saved network", wifiPickAuto(list, n, "Phone") == 1);
    check("a preferred secured unsaved network is never auto-joined", wifiPickAuto(list, n, "Cafe") == 0);
    check("a manually picked open network is preferred", wifiPickAuto(list, n, "Free") == 3);
    check("preferred but out of range -> strongest saved", wifiPickAuto(list, n, "Gone") == 0);
    check("join rules: saved yes, open yes, secured unsaved no",
          wifiCanJoin(list[0]) && wifiCanJoin(list[3]) && !wifiCanJoin(list[2]));
  }
  {
    WifiEntry scan[] = {net("Cafe", -40, true), net("Free", -50, false)};
    WifiEntry list[WIFI_LIST_MAX];
    uint8_t n = wifiBuildList(scan, 2, SAVED, NSAVED, list);
    check("no saved network in range -> no auto pick (open unsaved not auto-joined)", wifiPickAuto(list, n, nullptr) == -1);
    check("empty scan -> empty list, no pick", wifiBuildList(scan, 0, SAVED, NSAVED, list) == 0 && wifiPickAuto(list, 0, "Ward-5") == -1);
  }
  {
    WifiEntry scan[] = {net("OpenLab", -85, false)};
    WifiEntry list[WIFI_LIST_MAX];
    uint8_t n = wifiBuildList(scan, 1, SAVED, NSAVED, list);
    check("a saved open network is auto-joined", wifiPickAuto(list, n, nullptr) == 0 && list[0].saved == 2);
  }
  {
    WifiEntry scan[20];
    char name[8];
    for (int i = 0; i < 19; i++) {
      std::snprintf(name, sizeof(name), "N%02d", i);
      scan[i] = net(name, (int16_t)(-50 - i), true);
    }
    scan[19] = net("Phone", -95, true);
    WifiEntry list[WIFI_LIST_MAX];
    uint8_t n = wifiBuildList(scan, 20, SAVED, NSAVED, list);
    bool phoneKept = n == WIFI_LIST_MAX && std::strcmp(list[0].ssid, "Phone") == 0;
    bool weakestDropped = true;
    for (uint8_t i = 0; i < n; i++) {
      if (std::strcmp(list[i].ssid, "N18") == 0 || std::strcmp(list[i].ssid, "N17") == 0 || std::strcmp(list[i].ssid, "N16") == 0) weakestDropped = false;
    }
    check("full list keeps a weak saved network and drops the weakest unsaved", phoneKept && weakestDropped);
  }
  {
    WifiEntry scan[] = {net("0123456789012345678901234567890123456789", -50, true)};
    WifiEntry list[WIFI_LIST_MAX];
    wifiBuildList(scan, 1, SAVED, NSAVED, list);
    check("32-char SSID stays terminated", std::strlen(list[0].ssid) == 32);
  }

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
