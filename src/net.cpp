#include "net.h"
#include <Arduino.h>
#include <WiFi.h>
#include "config.h"

void netBegin()
{
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(AP_SSID, AP_PASS, 1, 0, 4); // channel 1, visible, up to 4 phones/laptops
  Serial.println(ok ? "Wi-Fi network \"" + String(AP_SSID) + "\" is up." : "Could not start the Wi-Fi network!");
  Serial.println("Join it, then open http://" + WiFi.softAPIP().toString());
}
