#include "aprsis.h"
#include <WiFi.h>
#include "config.h"
#include "igate.h"
#include "leds.h"
#include "store.h"

namespace AprsIs {
namespace {

WiFiClient client;
LineCallback cb = nullptr;
bool wasConnected = false;
bool isVerified = false;
String srvName;
uint32_t sinceMs = 0, lastRxMs = 0, lastTryMs = 0;
uint32_t backoffMs = 5000;
bool firstTry = true;
char buf[520];
size_t blen = 0;

const uint32_t RX_TIMEOUT_MS = 120000;  // sunucu ~20 s'de bir "#" gönderir

void dropConnection(const char* why) {
  client.stop();
  if (wasConnected) Store::log(K_SYS, R_WARN, String("APRS-IS bağlantısı koptu: ") + why);
  wasConnected = false;
  isVerified = false;
  sinceMs = 0;
  blen = 0;
}

void handleLine() {
  buf[blen] = 0;
  String line(buf);
  blen = 0;
  if (line.length() == 0) return;
  if (line[0] == '#') {
    if (line.startsWith("# logresp")) {
      isVerified = line.indexOf(" verified") >= 0 && line.indexOf("unverified") < 0;
      int s = line.indexOf("server ");
      srvName = s >= 0 ? line.substring(s + 7) : String();
      srvName.trim();
      if (isVerified) {
        Store::log(K_SYS, R_INFO, "APRS-IS girişi doğrulandı (" + srvName + ")");
        backoffMs = 5000;
      } else {
        Store::log(K_SYS, R_WARN, "APRS-IS girişi DOĞRULANMADI: passcode yanlış, paketler aktarılmaz");
      }
    }
    return;
  }
  Store::stats.isRx++;
  if (cb) cb(line);
}

}  // namespace

void onLine(LineCallback c) { cb = c; }
bool connected() { return client.connected() && wasConnected; }
bool verified() { return connected() && isVerified; }
String serverName() { return srvName.length() ? srvName : cfg.isServer; }
uint32_t connectedSinceMs() { return sinceMs; }

void reconnect() {
  dropConnection("ayar değişti");
  lastTryMs = 0;
  firstTry = true;
  backoffMs = 5000;
}

bool send(const String& line) {
  if (!connected()) return false;
  String s = line + "\r\n";
  if (client.print(s) != s.length()) return false;
  Leds::pulse(Leds::L_TX, 40);
  return true;
}

void loop() {
  if (WiFi.status() != WL_CONNECTED || !callIsSet()) {
    if (wasConnected) dropConnection("WiFi yok");
    return;
  }
  if (wasConnected && !client.connected()) dropConnection("sunucu kapattı");

  if (!wasConnected) {
    if (!firstTry && millis() - lastTryMs < backoffMs) return;
    firstTry = false;
    lastTryMs = millis();
    if (!client.connect(cfg.isServer.c_str(), cfg.isPort, 4000)) {
      Store::log(K_SYS, R_WARN, "APRS-IS'e bağlanılamadı: " + cfg.isServer + ":" + String(cfg.isPort));
      backoffMs = min<uint32_t>(backoffMs * 2, 120000);
      return;
    }
    client.setNoDelay(true);
    String login = "user " + cfg.call + " pass " + String(effectivePasscode()) +
                   " vers ASELSAN4000-iGate " IGATE_SURUM;
    String flt = cfg.isFilter;
    String fwd = IGate::fwdFilter();          // RF'e aktarılacak istasyonlar uzakta da olsa gelsin
    if (fwd.length()) flt += (flt.length() ? " " : "") + fwd;
    if (flt.length()) login += " filter " + flt;
    client.print(login + "\r\n");
    wasConnected = true;
    isVerified = false;
    sinceMs = millis();
    lastRxMs = millis();
    Store::stats.isConnects++;
    Store::log(K_SYS, R_INFO, "APRS-IS'e bağlanıldı: " + cfg.isServer);
    return;
  }

  int budget = 2048;                     // tek turda en çok bu kadar bayt (döngüyü tıkamasın)
  while (client.available() && budget-- > 0) {
    int c = client.read();
    if (c < 0) break;
    lastRxMs = millis();
    if (c == '\n') handleLine();
    else if (c != '\r' && blen < sizeof(buf) - 1) buf[blen++] = (char)c;
  }
  if (millis() - lastRxMs > RX_TIMEOUT_MS) dropConnection("zaman aşımı");
}

}  // namespace AprsIs
