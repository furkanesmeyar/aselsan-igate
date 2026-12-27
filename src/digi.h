#pragma once
#include <Arduino.h>

// Telsiz + ESP yazılım çözücüsü birlikte: aynı paketin ikinci kopyasını ayıklama ve ESP destekli
// digipeater (telsizin çözemediği paketleri telsize TXR: ile tekrarlatma; kurallar ax25digi.h).
namespace Digi {

// TNC2 satırının anahtarı: gönderen>hedef + bilginin ilk 60 karakteri (yol / satır sonu biçimi
// farklı olabilir; telsiz 140 bayttan uzun çerçeveyi kısaltır). 0 = geçersiz satır.
uint32_t lineKey(const String& line);
// Bu paket 10 s içinde öbür kaynaktan (1 telsiz, 2 ESP) gelmediyse true (işlenmeli)
bool firstCopy(const String& line, uint8_t via);

// ESP'nin çözdüğü çerçeve (FCS hariç): DIGI_WAIT_MS sonra, telsiz aynı paketi vermediyse tekrarlat
void schedule(const uint8_t* f, size_t n, uint32_t key);
void loop();

}  // namespace Digi
