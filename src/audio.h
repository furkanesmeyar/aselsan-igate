#pragma once
#include <Arduino.h>

// Telsizin ses çıkışı (opsiyon bacak 4) -> ESP ADC (sürekli / DMA) ve susturma bilgisi (bacak 10).
// Arka planda bir görev ADC'yi hep okur: örnekler yazılım AFSK çözücüsüne (afsk.h) ve istenirse
// web'deki seviye ölçümü / WAV kaydına (dinleme musluğu) gider.
namespace Audio {

const uint32_t RATE = 19200;          // örnek / s (1200 baud'da bit başına 16)

bool supported();
void begin();                         // ADC görevini başlatır (destekleniyorsa)
bool sqlOpen();                       // susturma açık (bacak 10 aktif düşük)
int sqlRaw();                         // pin seviyesi (0 / 1), yok: -1

// Dinleme musluğu (web: seviye / WAV). Çözücü bu sırada da çalışır.
bool start(String& err);
void stop();
// En çok n örnek (12 bit ham, 0..4095); dönen: okunan örnek sayısı
size_t read(uint16_t* out, size_t n, uint32_t timeoutMs);
bool running();

// Yazılım çözücü
void setDecoder(bool on);
void setFixBits(bool on);             // CRC'si tutmayan çerçevede bit düzeltme
bool decoderOn();
// çözülen bir paket varsa TNC2 satırı ve ham çerçevesi (FCS hariç; frame en az Afsk::MAX_FRAME bayt)
// fixed: paket bit düzeltmesiyle kurtarıldı
bool poll(String& line, uint8_t* frame, size_t& n, bool* fixed = nullptr);
struct DecStats {
  uint32_t frames, flags, badFcs, notAprs, dropped, fixed;
  uint32_t rate;                      // ölçülen örnek / s (19200 olmalı)
  uint32_t perSlicer[7];
  int32_t level;                      // ses genliği (ADC sayımı, ortalama mutlak; süzgeç sonrası)
  bool dcd;
  uint32_t lastMs;                    // son çözülen paket (millis), 0 = yok
};
DecStats stats();

}  // namespace Audio
