#pragma once
#include <Arduino.h>

// RF (telsiz) -> APRS-IS aktarma kuralları, istasyon tablosu, iGate beacon'ı
namespace IGate {

void begin();
void loop();
void handleRfLine(const String& line);
void handleIsLine(const String& line);
uint32_t lastBeaconMs();
bool positionSet();
String beaconText();

}  // namespace IGate
