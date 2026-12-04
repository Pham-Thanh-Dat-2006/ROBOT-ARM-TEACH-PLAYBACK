#pragma once
#define WIFI_AP 1
struct FakeWiFi {
  void mode(int) {}
  bool softAP(const char *, const char *) { return true; }
  const char *softAPIP() { return "192.168.4.1"; }
} static WiFi;
