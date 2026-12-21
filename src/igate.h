#pragma once
#include <Arduino.h>

// RF (telsiz) -> APRS-IS aktarma kuralları, istasyon tablosu, iGate beacon'ı;
// telsiz destekliyorsa APRS-IS -> RF mesaj aktarımı ve RF beacon'ı
namespace IGate {

void begin();
void loop();
void handleRfLine(const String& line);
void handleIsLine(const String& line);
uint32_t lastBeaconMs();
bool positionSet();
String beaconText();

// RF'e gönderme (telsiz AT V0-37+): elle deneme paketi; sonuç günlüğe düşer
bool txManual(const String& info, String& err);
uint32_t lastRfBeaconMs();

// Bu cihazın oluşturduğu nesneler (objects.cpp)
const uint8_t TX_TAG_OBJECT = 5;
void ownObject(const String& tnc2, bool killed);   // istasyon tablosuna "kendi nesnemiz" olarak yazar

}  // namespace IGate
