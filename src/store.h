#pragma once
#include <Arduino.h>

// Duyulan istasyonlar, paket günlüğü ve sayaçlar (RAM'de; ESP32 yeniden başlayınca silinir)

enum Source : uint8_t { SRC_RF = 1, SRC_IS = 2 };

struct Station {
  char call[10] = {0};
  bool used = false;
  bool hasPos = false;
  bool object = false;
  bool own = false;             // bu cihazın oluşturduğu nesne
  bool direct = false;          // son RF paketi doğrudan duyuldu (yolda '*' yok)
  double lat = 0, lon = 0;
  char tab = '/', code = '/';
  uint32_t lastMs = 0;
  uint32_t lastRfMs = 0;
  uint16_t rfCount = 0, isCount = 0;
  char path[64] = {0};          // son RF paketinin yolu
  char comment[48] = {0};
};

enum Kind : uint8_t { K_RF = 0, K_BEACON = 1, K_SYS = 2, K_TX = 3 };   // K_TX: telsizden RF'e
enum Result : uint8_t {
  R_GATED = 0,      // APRS-IS'e aktarıldı
  R_DUP,            // 30 s içinde aynısı aktarıldı
  R_NOGATE,         // yol TCPIP / NOGATE / RFONLY / q... içeriyor
  R_QUERY,          // genel sorgu (?)
  R_THIRD,          // aktarılmayan üçüncü taraf paketi
  R_INVALID,        // TNC2 biçimine uymuyor
  R_OFF,            // aktarma kapalı
  R_NOCONN,         // APRS-IS bağlı değil
  R_SENT,           // (beacon) gönderildi
  R_INFO,           // sistem olayı
  R_WARN,           // sistem uyarısı
  R_TX_OK,          // (RF'e) telsiz gönderdi
  R_TX_ERR,         // telsiz HATA dedi
  R_TX_BUSY,        // telsiz hep MEŞGUL dedi, bırakıldı
  R_TX_NOREPLY,     // telsiz cevap vermedi (firmware AT V0-37'den eski / APRS ekranında değil)
  R_TX_LONG,        // 115 bayta sığmadı
  R_TX_LIMIT,       // hız sınırı / kuyruk dolu
};

struct LogEntry {
  uint32_t id = 0;
  uint32_t ms = 0;
  Kind kind = K_SYS;
  Result res = R_INFO;
  uint8_t via = 0;              // RF paketi: 1 telsiz çözdü, 2 ESP (yazılım çözücü) çözdü
  String text;
};

struct Stats {
  uint32_t rfRx = 0, gated = 0, dup = 0, filtered = 0, invalid = 0, notGated = 0;
  uint32_t beacons = 0, isRx = 0, isConnects = 0;
  uint32_t isToRf = 0, rfBeacons = 0;   // RF'e gönderilmek üzere kuyruğa alınan
  // RF paketini kim çözdü: telsiz, ESP (yazılım çözücü), ikisi de (10 s içinde aynı paket)
  uint32_t rxRadio = 0, rxEsp = 0, rxBoth = 0;
  uint32_t espDigi = 0;                 // ESP destekli digi: telsize verilen çerçeve
};

namespace Store {
const int MAX_STATIONS = 100;
const int MAX_LOG = 60;

extern Stats stats;

Station* update(const String& call, Source src);   // bulur ya da en eskisinin yerine açar
const Station* stations();
int stationCount();

void log(Kind k, Result r, const String& text, uint8_t via = 0);
Station* find(const String& call);
void remove(const String& call);
const LogEntry* logAt(int i);                       // 0 = en eski
int logCount();
uint32_t lastLogId();
}  // namespace Store
