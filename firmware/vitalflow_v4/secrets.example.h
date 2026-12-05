// Copy to secrets.h (git-ignored) and fill in.
#pragma once
// Marks this format. Without it the sketch treats secrets.h as the old one-network
// format (WIFI_SSID / WIFI_PASSWORD) and uses its built-in DATABASE_URL.
#define SECRETS_HAS_WIFI_NETS 1
// Saved Wi-Fi networks, up to 6. The unit joins the last one that worked if it is
// in range, else the strongest saved one.
// An empty password means an open network. WPA2-Enterprise is not supported.
const WifiNet WIFI_NETS[] = {
  {"your-ssid", "your-password"},
  {"your-phone-hotspot", "its-password"},
};
// Firebase Console > Realtime Database: the URL at the top of the Data tab.
const char *DATABASE_URL = "https://your-project-default-rtdb.your-region.firebasedatabase.app";
// Firebase Console > Project settings > Service accounts > Database secrets.
const char *DATABASE_SECRET = "PASTE_DATABASE_SECRET_HERE";
// Password for the bedside hotspot (DripTrace-<bed>). 8+ characters.
const char *AP_PASSWORD = "change-me-123";
