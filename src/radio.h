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
// Tanı sürümü telsiz yazılımının (yATOLYE + aprs_tani.inc) her yayından sonra yazdığı satır:
// "DBG:K=.. B=.. C=.. O=.. M=.. S=.. H=<16 x 4 hane>". Kayda okunur özet yazılır.
const String& lastDiag();     // son DBG satırı (ham)
uint32_t lastDiagMs();        // 0 = hiç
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
// Ham AX.25 çerçevesi (FCS hariç, 16..138 bayt) -> "TXR:<onaltılık>" (telsiz AT V0-38+). Sonuçta
// info onaltılık metindir.
bool txQueueRaw(const uint8_t* frame, size_t n, uint8_t tag);
void onTx(TxCallback cb);
const TxStats& txStats();
uint8_t txPending();                       // kuyrukta + gönderilmiş, cevap bekleyen
int8_t txSupport();                        // 1 var, 0 cevap yok, -1 bilinmiyor

// --- Telsiz yazılımı güncelleme (telsizin kendi seri yükleyicisi; ASELSAN_4000 disasm/seri_protokol.md) ---
// 0D 03: telsiz yükleyiciyi RAM'e alır, flash'ın TAMAMINI siler; 128 baytlık bloklar yazılır, geri okunup
// doğrulanır (tutmazsa silip baştan, en çok 3 kez), 04 01 ile yeni yazılım açılır. Silmeden sonra iş
// yarıda kalırsa telsiz kapatılmamalı: yükleyici RAM'de bekler, yükleme baştan başlatılabilir.
// reader: görüntüden oku (adres 0x2000..0x1FFFF; boş yer 0xFF). blockUsed: blok yazılacak mı.
typedef bool (*FwReader)(uint32_t addr, uint8_t* buf, size_t n);
enum FwPhase : uint8_t { FW_IDLE = 0, FW_CONNECT, FW_ERASE, FW_WRITE, FW_VERIFY, FW_RESET, FW_CHECK, FW_DONE, FW_FAIL };
struct FwStatus {
  volatile uint8_t phase = FW_IDLE;
  volatile uint8_t attempt = 0;
  volatile uint32_t done = 0, total = 0;
  volatile bool erased = false;          // flash silindi: telsiz yükleyicide (kapatılmamalı)
  char msg[160] = "";
  uint32_t startMs = 0, endMs = 0;
};
const uint32_t FW_LO = 0x2000, FW_HI = 0x20000, FW_BLOCK = 128;
// Engelleyen çağrı (~5-6 dk). Ayrı bir görevden çağrılmalı; sürerken Radio::loop() ve diğer telsiz
// işlemleri durur, telsizden gelen satırlar atılır. used: (FW_HI-FW_LO)/FW_BLOCK bitlik blok haritası.
bool fwWrite(FwReader reader, const uint8_t* used);
bool fwActive();
const FwStatus& fwStatus();

}  // namespace Radio
