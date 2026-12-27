#pragma once
#include <Arduino.h>

// Telsiz (ASELSAN 4000, yATOLYE) yazılım dosyası: ESP'nin "spiffs" bölümüne (128 KB = telsiz flash'ı
// 0x00000..0x1FFFF) olduğu gibi yazılır; denetlenir; Radio::fwWrite ile telsize yüklenir.
// Kabul edilen biçimler: S-record (.HEX / .S19 / .S28, S1/S2/S3) ya da düz görüntü (.bin, adres 0'dan,
// en çok 131072 bayt). 0x0000..0x1FFF yazılmaz (işlemcinin RAM / SFR alanı).
namespace RadioFw {

struct Check {
  bool present = false;      // bölümde dosya var
  bool ok = false;           // yüklenebilir
  String error;              // ok değilse neden
  String version;            // "AT V0-38"
  String date;               // "24.12.2026"
  String text;               // başlıktaki metin
  uint32_t blocks = 0;       // yazılacak 128 baytlık blok
  uint32_t bytes = 0;        // dosyadan alınan bayt
  bool sumFixed = false;     // ROM sağlama toplamı yazarken düzeltilecek
  uint16_t romSum = 0, storedSum = 0;
  String name;               // yüklenen dosyanın adı
};

void begin();

// Yükleme (web): start -> chunk... -> finish. false: hata (err)
bool uploadStart(const String& name, String& err);
bool uploadChunk(const uint8_t* d, size_t n, String& err);
bool uploadFinish(String& err);
void uploadAbort();

const Check& check();
bool startWrite(String& err);   // telsize yazmayı ayrı görevde başlat
void loop();                    // bitince kayda yaz

}  // namespace RadioFw
