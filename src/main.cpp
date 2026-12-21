// ASELSAN 4021 / 4025 (yATOLYE AT V0-35+) için ESP32 APRS iGate
//
// Telsiz APRS ekranında ve "APRS IG*" açıkken çözdüğü her paketi seri porttan (RS232,
// 9600 8N1) TNC2 metni olarak verir. ESP32 bu satırları MAX3232 üzerinden okur, süzer ve
// WiFi ile APRS-IS'e aktarır. Digipeater (RF'te tekrar) telsizin kendi işidir; ESP32 telsizin
// APRS DG ayarını servis protokolüyle açıp kapatabilir.

#include <Arduino.h>
#include "aprsis.h"
#include "config.h"
#include "igate.h"
#include "net.h"
#include "objects.h"
#include "radio.h"
#include "store.h"
#include "web.h"

// Bağlantılar: platformio.ini'de karta göre (-DPIN_RADIO_RX=... ). Varsayılan ESP32 DevKit.
#ifndef PIN_RADIO_RX
#define PIN_RADIO_RX 16   // MAX3232 R1OUT  <- telsiz Tx Veri (opsiyon 7 / mikrofon 6)
#endif
#ifndef PIN_RADIO_TX
#define PIN_RADIO_TX 17   // MAX3232 T1IN   -> telsiz Rx Veri (opsiyon 15 / mikrofon 7)
#endif
#ifndef PIN_LED
#define PIN_LED 2         // paket gelince yanıp söner; -1 = yok
#endif
#ifndef LED_ON
#define LED_ON HIGH
#endif
#ifndef PIN_BOOT
#define PIN_BOOT 0        // BOOT düğmesi: 8 s basılı tut = fabrika ayarları
#endif

static void led(bool on) {
  if (PIN_LED >= 0) digitalWrite(PIN_LED, on ? LED_ON : !LED_ON);
}

static uint32_t ledOffAt = 0;
static uint32_t lastBoots = 0;
static uint32_t bootDownSince = 0;

static void onRfLine(const String& line) {
  led(true);
  ledOffAt = millis() + 80;
  IGate::handleRfLine(line);
}

void setup() {
  Serial.begin(115200);
  if (PIN_LED >= 0) pinMode(PIN_LED, OUTPUT);
  led(false);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  configLoad();
  Store::log(K_SYS, R_INFO, String("ASELSAN iGate ") + IGATE_SURUM + " açıldı");
  Radio::begin(PIN_RADIO_RX, PIN_RADIO_TX);
  Radio::onLine(onRfLine);
  AprsIs::onLine(IGate::handleIsLine);
  Net::begin();
  Web::begin();
  IGate::begin();
  Objects::begin();
}

void loop() {
  Radio::loop();
  Net::loop();
  AprsIs::loop();
  Radio::loop();
  IGate::loop();
  Objects::loop();
  Web::loop();

  if (Radio::bootFrames() != lastBoots) {
    lastBoots = Radio::bootFrames();
    Store::log(K_SYS, R_INFO, "Telsiz açıldı / yeniden başladı");
  }
  if (ledOffAt && (int32_t)(millis() - ledOffAt) > 0) {
    led(false);
    ledOffAt = 0;
  }
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!bootDownSince) bootDownSince = millis();
    if (millis() - bootDownSince > 8000) {
      configFactoryReset();
      Serial.println("Fabrika ayarları: yeniden başlıyor");
      delay(200);
      ESP.restart();
    }
  } else {
    bootDownSince = 0;
  }
  delay(1);
}
