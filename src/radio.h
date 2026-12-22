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
void setPins(int rxPin, int txPin);   // seri hattı başka pinlerle yeniden kur (ayar değişince)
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

// --- Seri porttan gönderme (yATOLYE AT V0-37+, ASELSAN_4000 PR #1) ---
// Telsiz APRS ekranındayken "TX:<bilgi alanı>" satırını kendi çağrısıyla
// <çağrı>>APIZCI,WIDE2-1:<bilgi alanı> olarak 144,800'de gönderir, "TX:OK" / "TX:MESGUL" /
// "TX:HATA" ile cevap verir. Eski firmware cevap vermez.
const size_t TX_MAX_INFO = 115;              // yalnız yazdırılabilir ASCII

enum TxResult : uint8_t {
  TX_OK = 0,        // telsiz gönderdi
  TX_ERR,           // telsiz HATA dedi (bozuk satır / geçersiz çağrı / verici açılmadı)
  TX_GAVEUP,        // telsiz sürekli MEŞGUL dedi
  TX_NOREPLY,       // cevap yok (firmware eski ya da telsiz APRS ekranında değil)
};

struct TxStats {
  uint32_t ok = 0, err = 0, busy = 0, gaveUp = 0, noReply = 0, dropped = 0;
  uint32_t lastReplyMs = 0;                  // 0 = telsiz hiç TX: cevabı vermedi
};

typedef void (*TxCallback)(uint8_t tag, const String& info, TxResult r);

bool txValid(const String& info);
bool txQueue(const String& info, uint8_t tag);   // false: geçersiz ya da kuyruk dolu
void onTx(TxCallback cb);
const TxStats& txStats();
uint8_t txPending();                       // kuyrukta + gönderilmiş, cevap bekleyen
int8_t txSupport();                        // 1 var, 0 cevap yok, -1 bilinmiyor

}  // namespace Radio
