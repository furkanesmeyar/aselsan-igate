// ASELSAN 4021 / 4025 (yATOLYE AT V0-35+) için ESP32 APRS iGate
//
// Telsiz APRS ekranında ve "APRS IG*" açıkken çözdüğü her paketi seri porttan (RS232,
// 9600 8N1) TNC2 metni olarak verir. ESP32 bu satırları MAX3232 üzerinden okur, süzer ve
// WiFi ile APRS-IS'e aktarır. Digipeater (RF'te tekrar) telsizin kendi işidir; ESP32 telsizin
// APRS DG ayarını servis protokolüyle açıp kapatabilir.

#include <Arduino.h>
#include "afsk.h"
#include "aprsis.h"
#include "digi.h"
#include "audio.h"
#include "config.h"
#include "igate.h"
#include "leds.h"
#include "net.h"
#include "objects.h"
#include "radio.h"
#include "radiofw.h"
#include "store.h"
#include "web.h"

#include "pins.h"

static uint32_t lastBoots = 0;
static uint32_t bootDownSince = 0;

// via: 1 telsiz, 2 ESP; fixed: ESP bit düzeltmesiyle kurtardı (kayıtta 4 olarak işaretlenir)
static bool rfLine(const String& line, uint8_t via, bool fixed = false) {
  if (via == 1) Store::stats.rxRadio++;
  else Store::stats.rxEsp++;
  if (!Digi::firstCopy(line, via)) return false;
  Leds::pulse(Leds::L_RX, 80);
  IGate::handleRfLine(line, fixed ? 4 : via);
  return true;
}

static void onRfLine(const String& line) { rfLine(line, 1); }

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  configLoad();
  Leds::begin();
  Store::log(K_SYS, R_INFO, String("ASELSAN iGate ") + IGATE_SURUM + " açıldı");
  Radio::begin(cfg.radioRx, cfg.radioTx);
  Radio::onLine(onRfLine);
  RadioFw::begin();
  Audio::begin();
  Audio::setDecoder(cfg.afskOn);
  Audio::setFixBits(cfg.afskFix);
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
  RadioFw::loop();
  String sw;
  static uint8_t swf[Afsk::MAX_FRAME];
  size_t swn = 0;
  bool swFix = false;
  while (Audio::poll(sw, swf, swn, &swFix))
    if (rfLine(sw, 2, swFix)) Digi::schedule(swf, swn, Digi::lineKey(sw));
  Digi::loop();

  if (Radio::bootFrames() != lastBoots) {
    lastBoots = Radio::bootFrames();
    Store::log(K_SYS, R_INFO, "Telsiz açıldı / yeniden başladı");
  }
  Leds::loop();
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!bootDownSince) bootDownSince = millis();
    Leds::resetWarning(millis() - bootDownSince > 1000);
    if (millis() - bootDownSince > 8000 && !Radio::fwActive()) {
      configFactoryReset();
      Serial.println("Fabrika ayarları: yeniden başlıyor");
      delay(200);
      ESP.restart();
    }
  } else {
    bootDownSince = 0;
    Leds::resetWarning(false);
  }
  delay(1);
}
