#pragma once
#include <Arduino.h>

// ASELSAN 4021 / 4025 (yATOLYE) seri hattı: UART0'dan gelen TNC2 satırlarını ve ikili servis
// protokolü çerçevelerini (16 10 02 ... 10 03 00 00) ayırır. Servis protokolüyle telsizin
// APRS bilgileri okunur, APRS TR / DG / IG ayarı (EEPROM 0x733) değiştirilir.
namespace Radio {

// Telsizin APRS bölümü (EEPROM 0x6E0..0x733)
struct Info {
  bool valid = false;          // bölüm geçerli (AP, sürüm 1, sağlama tutuyor)
  String call;
  char symTable = '/', symCode = 'b';
  String lat, lon;             // "DDMM.mmN" / "DDDMM.mmE"
  uint16_t interval = 0;       // otomatik konum aralığı, s
  String comment;
  bool flagsValid = false;
  uint8_t flags = 0;           // bit 0 TR, bit 1 DG, bit 2 IG
  bool aprsScreen = false;     // EE[0x732] = A5: telsiz APRS ekranında
  uint32_t readMs = 0;
};

const uint8_t F_TR = 0x01, F_DG = 0x02, F_IG = 0x04;

typedef void (*LineCallback)(const String& line);

void begin(int rxPin, int txPin);
void loop();
void onLine(LineCallback cb);

bool readInfo(String& err);                       // sonuç: info()
bool setFlags(uint8_t flags, String& err);        // yazar, doğrular, telsizi yeniden başlatır
bool ping(String& err);

const Info& info();
uint32_t lastByteMs();      // 0 = hiç
uint32_t lastLineMs();
uint32_t bootFrames();      // telsizin açılışta gönderdiği bağlantı çerçevesi sayısı
uint32_t badLines();
bool busy();

}  // namespace Radio
