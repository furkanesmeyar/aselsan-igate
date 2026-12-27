#pragma once
#include <Arduino.h>
#include "pins.h"

// Kalıcı ayarlar (ESP32 NVS / Preferences)
struct Config {
  // WiFi
  String wifiSsid;
  String wifiPass;
  String hostname = "igate";          // http://igate.local

  // iGate kimliği ve konumu (APRS-IS'e gönderilen beacon)
  String call = "N0CALL-10";
  int32_t passcode = -1;              // -1: çağrı işaretinden hesapla
  double lat = 0, lon = 0;            // ondalık derece; 0,0 = ayarlanmadı (beacon yok)
  char symTable = 'R';                // R& = yalnız alan (RX) iGate
  char symCode = '&';
  String comment = "ASELSAN 4000 iGate";
  uint16_t beaconMin = 20;            // dakika, 0 = kapalı (en az 10)

  // APRS-IS
  String isServer = "euro.aprs2.net";
  uint16_t isPort = 14580;
  String isFilter = "m/30";           // haritada çevredeki APRS-IS istasyonları; boş = yok
  bool gateOn = true;                 // RF -> APRS-IS aktarımı

  // RF'e gönderme (telsiz yATOLYE AT V0-37+ "TX:" komutu; eski firmware'de etkisiz)
  bool txOn = false;                  // APRS-IS -> RF: RF'te duyulan istasyonlara gelen mesajlar
  uint16_t txHeardMin = 30;          // alıcı en çok bu kadar dakika önce RF'te duyulmuş olmalı (5-180)
  uint16_t txMaxKm = 0;               // alıcı iGate'e en çok bu kadar km uzakta, 0 = sınır yok
  bool txDirectOnly = false;          // alıcı doğrudan (digi'siz) duyulmuş olmalı
  // APRS-IS -> RF: bu istasyonların her paketi (deprem / hava uyarısı, bülten, nesne...) RF'e aktarılır.
  // Virgül ya da boşlukla ayrılmış çağrılar; SSID'siz yazılan her SSID'yi kapsar (YM2UDM = YM2UDM-*).
  String rfFwdCalls;
  uint16_t rfFwdMin = 10;             // aynı paket (gönderen + bilgi) en erken kaç dakikada bir yeniden
  uint16_t rfBeaconMin = 0;           // iGate konumunu telsizden RF'te de gönder, dakika, 0 = kapalı

  // Haritada (panel ve /ekran) APRS-IS'ten gelen istasyonlar da gösterilsin mi (panelden açılır)
  bool mapIs = false;

  // Yazılım AFSK çözücü: telsizin ses çıkışı (opsiyon bacak 4) ESP'ye bağlıysa paketleri ESP de
  // çözer; telsizin kendi çözdükleriyle birlikte aktarılır (aynı paket bir kez)
  bool afskOn = true;
  bool afskFix = true;                // çözücüde bit düzeltme
  // ESP destekli digipeater: yazılım çözücünün çözüp telsizin kaçırdığı paketleri telsizin digi
  // kurallarıyla düzenleyip telsize TXR: ile gönderir (telsiz AT V0-38+). Telsizin DG'si kapalıysa çalışmaz.
  bool digiOn = false;
  String digiCall;                    // yola yazılan çağrı; boş = telsizden okunan çağrı
  String radioCall;                   // son 'Telsizden oku'da okunan çağrı (yeniden başlamada unutulmasın)

  // Telsiz seri hattı (MAX3232 üzerinden). Varsayılan: platformio.ini PIN_RADIO_RX / PIN_RADIO_TX
  int8_t radioRx = PIN_RADIO_RX;      // ESP32 RX <- telsiz Tx Veri
  int8_t radioTx = PIN_RADIO_TX;      // ESP32 TX -> telsiz Rx Veri

  // Durum LED'leri (leds.h): güç, internet, igate, rx, tx. -1 = yok.
  // Varsayılan: kartın üzerindeki LED RX'i gösterir (kartı LOW ile yanıyorsa ters).
  int8_t ledPin[5] = {-1, -1, -1, -1, -1};
  uint8_t ledInv = 0;                 // bit i: LED i LOW ile yanar

  // Yönetim
  String adminPass = "aselsan";       // web ayar sayfası (kullanıcı adı: admin)
};

extern Config cfg;

void configLoad();
void configSave();
void configFactoryReset();
void ledDefaults(Config& c);

int aprsPasscode(const String& call);
int32_t effectivePasscode();
bool callIsSet();                     // N0CALL değil ve geçerli
