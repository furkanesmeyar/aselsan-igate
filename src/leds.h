#pragma once
#include <Arduino.h>

// Durum LED'leri. Pinler web arayüzünden seçilir (cfg.ledPin), derleme gerekmez.
//   GÜÇ       yanık: çalışıyor · hızlı yanıp söner: BOOT düğmesi basılı (fabrika ayarı uyarısı)
//   İNTERNET  yanık: APRS-IS doğrulandı · yavaş: WiFi var, APRS-IS yok · hızlı: kurulum ağı açık · sönük: WiFi yok
//   IGATE     yanık: telsizden son 30 dk'da veri geldi · yavaş: telsizden veri yok · sönük: aktarma kapalı
//   RX        RF'ten her pakette kısa yanar
//   TX        APRS-IS'e her gönderimde kısa, telsiz RF'te gönderince uzun yanar
namespace Leds {

enum Id : uint8_t { L_POWER = 0, L_NET, L_IGATE, L_RX, L_TX, L_COUNT };

void begin();
void apply();                  // cfg.ledPin / ledInv değişince pinleri yeniden kur
void loop();
void pulse(Id id, uint16_t ms);
void test();                   // LED'leri sırayla yakar (~3 s)
void resetWarning(bool on);    // BOOT basılı: fabrika ayarına gidiliyor

bool pinUsable(int pin, String& why);   // bu kartta LED için kullanılabilir mi (telsiz pinleri hariç)
bool pinOk(int pin, bool output, String& why);   // kart düzeyi: flash/USB/BOOT pini değil, çıkış olabilir
const char* name(Id id);

}  // namespace Leds
