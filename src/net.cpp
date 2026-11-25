#include "net.h"
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include "config.h"
#include "store.h"

namespace Net {
namespace {

DNSServer dns;
bool ap = false;
bool staWasUp = false;
uint32_t tStart = 0, tStaUp = 0, tRetry = 0;
String ssidAp;
const uint32_t STA_WAIT_MS = 20000;      // bu süre bağlanamazsa AP açılır

void startAp() {
  if (ap) return;
  WiFi.mode(cfg.wifiSsid.length() ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(ssidAp.c_str(), AP_PASS());
  dns.start(53, "*", WiFi.softAPIP());
  ap = true;
  Store::log(K_SYS, R_INFO, "Kurulum ağı açıldı: " + ssidAp + " (şifre " + AP_PASS() + "), http://" +
                                WiFi.softAPIP().toString());
}

void stopAp() {
  if (!ap) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  ap = false;
  Store::log(K_SYS, R_INFO, "Kurulum ağı kapatıldı");
}

}  // namespace

const char* AP_PASS() { return "aselsan4000"; }
bool apActive() { return ap; }
String apSsid() { return ssidAp; }

void begin() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char b[32];
  snprintf(b, sizeof b, "ASELSAN-iGate-%02X%02X", mac[4], mac[5]);
  ssidAp = b;
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(cfg.hostname.c_str());
  tStart = millis();
  if (cfg.wifiSsid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
  } else {
    startAp();
  }
}

void loop() {
  if (ap) dns.processNextRequest();
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !staWasUp) {
    staWasUp = true;
    tStaUp = millis();
    Store::log(K_SYS, R_INFO, "WiFi bağlandı: " + WiFi.SSID() + " " + WiFi.localIP().toString());
    MDNS.end();
    if (MDNS.begin(cfg.hostname.c_str())) MDNS.addService("http", "tcp", 80);
  } else if (!up && staWasUp) {
    staWasUp = false;
    tStart = millis();
    Store::log(K_SYS, R_WARN, "WiFi bağlantısı koptu");
  }
  if (!cfg.wifiSsid.length()) return;
  // STA bağlanamadı: AP aç (STA denemesi arka planda sürer)
  if (!up && !ap && millis() - tStart > STA_WAIT_MS) startAp();
  // STA 60 s'dir bağlı ve AP'de kimse yok: AP'yi kapat
  if (up && ap && millis() - tStaUp > 60000 && WiFi.softAPgetStationNum() == 0) stopAp();
  // AP açıkken STA'yı ara ara yeniden dene
  if (!up && ap && millis() - tRetry > 30000) {
    tRetry = millis();
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
  }
}

}  // namespace Net
