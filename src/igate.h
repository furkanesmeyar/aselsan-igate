#pragma once
#include <Arduino.h>

// RF (telsiz) -> APRS-IS aktarma kuralları, istasyon tablosu, iGate beacon'ı;
// telsiz destekliyorsa APRS-IS -> RF mesaj aktarımı ve RF beacon'ı
namespace IGate {

void begin();
void loop();
void handleRfLine(const String& line, uint8_t via = 0);   // via: 1 telsiz, 2 ESP çözücü
void handleIsLine(const String& line);
uint32_t lastBeaconMs();
bool positionSet();
String beaconText();

// RF'e gönderme (telsiz AT V0-37+): elle deneme paketi; sonuç günlüğe düşer
bool txManual(const String& info, String& err);
uint32_t lastRfBeaconMs();

// IS -> RF aktarma listesi (cfg.rfFwdCalls): APRS-IS sunucu filtresi eki ("b/..."), boşsa ""
String fwdFilter();
// Panelden gelen listeyi denetler, büyük harfe çevirip virgülle birleştirir
bool fwdListNormalize(const String& in, String& out, String& err);

// Bu cihazın oluşturduğu nesneler (objects.cpp)
const uint8_t TX_TAG_OBJECT = 5;
const uint8_t TX_TAG_DIGI = 7;      // ESP destekli digi (TXR:, info onaltılık)
void ownObject(const String& tnc2, bool killed);   // istasyon tablosuna "kendi nesnemiz" olarak yazar

}  // namespace IGate
