#pragma once
#include <Arduino.h>

// WiFi: istasyon (STA) bağlantısı; bağlanamazsa kurulum erişim noktası (AP) + captive portal
namespace Net {
void begin();
void loop();
bool apActive();
String apSsid();
const char* AP_PASS();
}  // namespace Net
