#pragma once
#include <Arduino.h>

// Bu cihazdan yayımlanan APRS nesneleri (ör. toplantı yeri, röle, etkinlik).
// Her nesne kendi aralığıyla APRS-IS'e (iGate çağrısıyla) ve/veya RF'e (telsizin çağrısıyla,
// AT V0-37+ TX: komutu) gönderilir. Silinen ya da kapatılan nesne "öldürülmüş" olarak bir kez
// gönderilir, haritalardan kalkar. Liste NVS'de saklanır.
namespace Objects {

const int MAX_OBJ = 10;
const size_t OBJ_NAME_MAX = 9, OBJ_COMMENT_MAX = 43;

struct Obj {
  char name[OBJ_NAME_MAX + 1] = {0};
  double lat = 0, lon = 0;
  char tab = '/', code = '[';
  char comment[OBJ_COMMENT_MAX + 1] = {0};
  uint16_t everyMin = 30;          // 0 = yalnız elle gönder
  bool toIs = true, toRf = false;
  bool on = true;
};

void begin();
void loop();

int count();
const Obj& at(int i);
uint32_t lastIsMs(int i);
uint32_t lastRfMs(int i);

// i < 0: yeni. Hata olursa err doldurulur.
bool put(int i, const Obj& o, String& err);
bool remove(int i, String& err);
bool sendNow(int i, String& err);

String packet(const Obj& o, bool killed);   // ";AD       *DDHHMMz..." bilgi alanı
bool timeValid();                            // NTP zamanı alındı

}  // namespace Objects
