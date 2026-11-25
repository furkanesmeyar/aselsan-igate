#include "web.h"
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include "aprs.h"
#include "aprsis.h"
#include "config.h"
#include "igate.h"
#include "json.h"
#include "net.h"
#include "radio.h"
#include "store.h"
#include "web_files.h"

namespace Web {
namespace {

WebServer server(80);
uint32_t restartAt = 0;
bool otaOk = false;
String otaErr;

long ageSec(uint32_t ms) { return ms ? (long)((millis() - ms) / 1000) : -1; }

void sendJson(const JsonW& j, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", j.s);
}

void sendErr(int code, const String& msg) {
  JsonW j;
  j.obj().kv("ok", false).kv("hata", msg).endObj();
  sendJson(j, code);
}

void sendOk(const char* msg = nullptr) {
  JsonW j;
  j.obj().kv("ok", true);
  if (msg) j.kv("mesaj", msg);
  j.endObj();
  sendJson(j);
}

bool auth() {
  if (server.authenticate("admin", cfg.adminPass.c_str())) return true;
  server.requestAuthentication(BASIC_AUTH, "ASELSAN iGate", "Yetki gerekli");
  return false;
}

bool serveFile(const String& path) {
  for (size_t i = 0; i < WEB_FILES_N; i++) {
    if (path == WEB_FILES[i].path) {
      server.sendHeader("Content-Encoding", "gzip");
      server.sendHeader("Cache-Control", "no-cache");
      server.send_P(200, WEB_FILES[i].mime, (const char*)WEB_FILES[i].data, WEB_FILES[i].len);
      return true;
    }
  }
  return false;
}

void radioInfoJson(JsonW& j) {
  const Radio::Info& r = Radio::info();
  j.key("telsiz").obj();
  j.kv("sonPaket", ageSec(Radio::lastLineMs()));
  j.kv("sonBayt", ageSec(Radio::lastByteMs()));
  j.kv("acilis", (unsigned long)Radio::bootFrames());
  j.kv("bozuk", (unsigned long)Radio::badLines());
  j.key("bilgi");
  if (!r.readMs) {
    j.nul();
  } else {
    j.obj()
        .kv("gecerli", r.valid)
        .kv("cagri", r.call)
        .key("sembol").str(String(r.symTable) + r.symCode)
        .kv("enlem", r.lat)
        .kv("boylam", r.lon)
        .kv("aralik", (int)r.interval)
        .kv("yorum", r.comment)
        .kv("aprsEkrani", r.aprsScreen)
        .kv("tr", (r.flags & Radio::F_TR) != 0)
        .kv("dg", (r.flags & Radio::F_DG) != 0)
        .kv("ig", (r.flags & Radio::F_IG) != 0)
        .kv("okunma", ageSec(r.readMs))
        .endObj();
  }
  j.endObj();
}

void hStatus() {
  JsonW j;
  j.obj();
  j.kv("surum", IGATE_SURUM);
  j.kv("kart", IGATE_KART);
  j.kv("cip", ESP.getChipModel());
  j.kv("calisma", (unsigned long)(millis() / 1000));
  j.kv("bellek", (unsigned long)ESP.getFreeHeap());

  j.key("wifi").obj()
      .kv("bagli", WiFi.status() == WL_CONNECTED)
      .kv("ssid", WiFi.SSID())
      .kv("ip", WiFi.localIP().toString())
      .kv("rssi", (int)WiFi.RSSI())
      .kv("ap", Net::apActive())
      .kv("apSsid", Net::apSsid())
      .kv("apIp", WiFi.softAPIP().toString())
      .kv("host", cfg.hostname)
      .endObj();

  uint32_t since = AprsIs::connectedSinceMs();
  j.key("is").obj()
      .kv("bagli", AprsIs::connected())
      .kv("dogrulandi", AprsIs::verified())
      .kv("sunucu", AprsIs::serverName())
      .kv("sure", ageSec(since))
      .kv("filtre", cfg.isFilter)
      .endObj();

  j.key("igate").obj()
      .kv("cagri", cfg.call)
      .kv("cagriAyarli", callIsSet())
      .kv("konumAyarli", IGate::positionSet())
      .kv("lat", cfg.lat, 6)
      .kv("lon", cfg.lon, 6)
      .key("sembol").str(String(cfg.symTable) + cfg.symCode)
      .kv("yorum", cfg.comment)
      .kv("aktarma", cfg.gateOn)
      .kv("beaconDk", (int)cfg.beaconMin)
      .kv("sonBeacon", ageSec(IGate::lastBeaconMs()))
      .endObj();

  const Stats& s = Store::stats;
  j.key("sayac").obj()
      .kv("rf", (unsigned long)s.rfRx)
      .kv("aktarilan", (unsigned long)s.gated)
      .kv("tekrar", (unsigned long)s.dup)
      .kv("filtre", (unsigned long)s.filtered)
      .kv("bozuk", (unsigned long)s.invalid)
      .kv("aktarilmayan", (unsigned long)s.notGated)
      .kv("beacon", (unsigned long)s.beacons)
      .kv("isRx", (unsigned long)s.isRx)
      .kv("isBaglanti", (unsigned long)s.isConnects)
      .endObj();

  radioInfoJson(j);
  j.endObj();
  sendJson(j);
}

void hStations() {
  JsonW j;
  j.s.reserve(16384);
  j.obj().key("k").arr();
  const Station* st = Store::stations();
  for (int i = 0; i < Store::stationCount(); i++) {
    const Station& s = st[i];
    if (!s.used) continue;
    j.obj().kv("c", s.call).kv("y", ageSec(s.lastMs)).kv("yr", ageSec(s.lastRfMs))
        .kv("rf", (int)s.rfCount).kv("is", (int)s.isCount);
    if (s.hasPos) {
      j.kv("lat", s.lat, 5).kv("lon", s.lon, 5).key("s").str(String(s.tab) + s.code);
    }
    if (s.object) j.kv("o", true);
    if (s.rfCount) j.kv("d", s.direct).kv("p", s.path);
    if (s.comment[0]) j.kv("m", s.comment);
    j.endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

void hLog() {
  uint32_t since = server.hasArg("since") ? strtoul(server.arg("since").c_str(), nullptr, 10) : 0;
  JsonW j;
  j.s.reserve(8192);
  j.obj().kv("son", (unsigned long)Store::lastLogId()).key("k").arr();
  for (int i = 0; i < Store::logCount(); i++) {
    const LogEntry* e = Store::logAt(i);
    if (!e || e->id <= since) continue;
    j.obj().kv("i", (unsigned long)e->id).kv("y", ageSec(e->ms)).kv("t", (int)e->kind)
        .kv("r", (int)e->res).kv("x", e->text).endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

void hConfigGet() {
  if (!auth()) return;
  JsonW j;
  j.obj()
      .kv("wifiSsid", cfg.wifiSsid)
      .kv("wifiPassVar", cfg.wifiPass.length() > 0)
      .kv("host", cfg.hostname)
      .kv("call", cfg.call)
      .kv("passcode", (int)cfg.passcode)
      .kv("passcodeHesap", aprsPasscode(cfg.call))
      .kv("lat", cfg.lat, 6)
      .kv("lon", cfg.lon, 6)
      .key("symTable").chr(cfg.symTable)
      .key("symCode").chr(cfg.symCode)
      .kv("comment", cfg.comment)
      .kv("beaconMin", (int)cfg.beaconMin)
      .kv("isServer", cfg.isServer)
      .kv("isPort", (int)cfg.isPort)
      .kv("isFilter", cfg.isFilter)
      .kv("gateOn", cfg.gateOn)
      .kv("varsayilanSifre", cfg.adminPass == "aselsan")
      .endObj();
  sendJson(j);
}

String argT(const char* n) {
  String v = server.arg(n);
  v.trim();
  return v;
}

void hConfigPost() {
  if (!auth()) return;
  Config n = cfg;
  if (server.hasArg("wifiSsid")) n.wifiSsid = argT("wifiSsid");
  if (server.hasArg("wifiPass") && server.arg("wifiPass").length()) n.wifiPass = server.arg("wifiPass");
  if (server.hasArg("wifiPassSil")) n.wifiPass = "";
  if (server.hasArg("host")) {
    n.hostname = argT("host");
    n.hostname.toLowerCase();
    if (!n.hostname.length()) n.hostname = "igate";
  }
  if (server.hasArg("call")) {
    n.call = argT("call");
    n.call.toUpperCase();
    if (!aprsCallValid(n.call)) return sendErr(400, "Çağrı işareti geçersiz (ör. TA1XF-10)");
  }
  if (server.hasArg("passcode")) {
    String p = argT("passcode");
    n.passcode = p.length() ? p.toInt() : -1;
    if (n.passcode > 32767) return sendErr(400, "Passcode 0..32767 olmalı");
  }
  if (server.hasArg("lat")) n.lat = argT("lat").toDouble();
  if (server.hasArg("lon")) n.lon = argT("lon").toDouble();
  if (fabs(n.lat) > 90 || fabs(n.lon) > 180) return sendErr(400, "Konum geçersiz");
  if (server.hasArg("symTable") && server.arg("symTable").length() == 1) n.symTable = server.arg("symTable")[0];
  if (server.hasArg("symCode") && server.arg("symCode").length() == 1) n.symCode = server.arg("symCode")[0];
  if (server.hasArg("comment")) {
    n.comment = argT("comment");
    if (n.comment.length() > 60) return sendErr(400, "Yorum en çok 60 karakter");
  }
  if (server.hasArg("beaconMin")) {
    long b = argT("beaconMin").toInt();
    if (b != 0 && b < 10) return sendErr(400, "Beacon aralığı en az 10 dakika (0 = kapalı)");
    n.beaconMin = (uint16_t)constrain(b, 0L, 1440L);
  }
  if (server.hasArg("isServer")) n.isServer = argT("isServer");
  if (server.hasArg("isPort")) n.isPort = (uint16_t)argT("isPort").toInt();
  if (server.hasArg("isFilter")) n.isFilter = argT("isFilter");
  if (server.hasArg("gateOn")) n.gateOn = server.arg("gateOn") == "1";
  if (server.hasArg("adminPass") && server.arg("adminPass").length()) {
    if (server.arg("adminPass").length() < 6) return sendErr(400, "Yönetici şifresi en az 6 karakter");
    n.adminPass = server.arg("adminPass");
  }

  bool wifiChanged = n.wifiSsid != cfg.wifiSsid || n.wifiPass != cfg.wifiPass || n.hostname != cfg.hostname;
  bool isChanged = n.call != cfg.call || n.passcode != cfg.passcode || n.isServer != cfg.isServer ||
                   n.isPort != cfg.isPort || n.isFilter != cfg.isFilter;
  cfg = n;
  configSave();
  Store::log(K_SYS, R_INFO, "Ayarlar kaydedildi");
  if (wifiChanged) {
    restartAt = millis() + 1500;
    sendOk("Kaydedildi. WiFi ayarı değişti, cihaz yeniden başlıyor.");
    return;
  }
  if (isChanged) AprsIs::reconnect();
  sendOk("Kaydedildi.");
}

void hRadioRead() {
  if (!auth()) return;
  String err;
  if (!Radio::readInfo(err)) return sendErr(502, err);
  JsonW j;
  j.obj().kv("ok", true);
  radioInfoJson(j);
  j.endObj();
  sendJson(j);
}

void hRadioFlags() {
  if (!auth()) return;
  uint8_t f = Radio::F_IG;                       // iGate için IG hep açık kalır
  if (server.arg("tr") == "1") f |= Radio::F_TR;
  if (server.arg("dg") == "1") f |= Radio::F_DG;
  String err;
  if (!Radio::setFlags(f, err)) return sendErr(502, err);
  Store::log(K_SYS, R_INFO, String("Telsiz ayarı yazıldı: TR ") + ((f & Radio::F_TR) ? "açık" : "kapalı") +
                                ", DG " + ((f & Radio::F_DG) ? "açık" : "kapalı") + ", IG açık; telsiz yeniden başlıyor");
  sendOk("Telsize yazıldı. Telsiz yeniden başlıyor (yaklaşık 10 s).");
}

void hRadioPing() {
  if (!auth()) return;
  String err;
  if (!Radio::ping(err)) return sendErr(502, err);
  sendOk("Telsiz cevap verdi.");
}

void hRestart() {
  if (!auth()) return;
  restartAt = millis() + 1000;
  sendOk("Yeniden başlıyor.");
}

void hFactory() {
  if (!auth()) return;
  configFactoryReset();
  restartAt = millis() + 1000;
  sendOk("Fabrika ayarlarına dönüldü, yeniden başlıyor.");
}

void hOtaDone() {
  if (!auth()) return;
  if (otaOk) {
    restartAt = millis() + 1500;
    sendOk("Yazılım yüklendi, yeniden başlıyor.");
  } else {
    sendErr(400, otaErr.length() ? otaErr : String("Yükleme başarısız"));
  }
}

void hOtaUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    otaOk = false;
    otaErr = "";
    if (!server.authenticate("admin", cfg.adminPass.c_str())) {
      otaErr = "Yetki yok";
      return;
    }
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) otaErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (otaErr.length()) return;
    if (Update.write(u.buf, u.currentSize) != u.currentSize) otaErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_END) {
    if (otaErr.length()) { Update.abort(); return; }
    if (Update.end(true)) {
      otaOk = true;
      Store::log(K_SYS, R_INFO, "Yeni yazılım yüklendi (" + String(u.totalSize) + " bayt)");
    } else {
      otaErr = Update.errorString();
    }
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaErr = "Yükleme yarıda kaldı";
  }
}

void hNotFound() {
  String uri = server.uri();
  if (serveFile(uri)) return;
  // Kurulum ağında captive portal: başka adres soran telefonu ayar sayfasına yönlendir
  if (Net::apActive()) {
    String host = server.hostHeader();
    if (host != WiFi.softAPIP().toString() && host != WiFi.localIP().toString() &&
        !host.equalsIgnoreCase(cfg.hostname + ".local")) {
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/ayar", true);
      server.send(302, "text/plain", "");
      return;
    }
  }
  server.send(404, "text/plain; charset=utf-8", "Bulunamadı");
}

}  // namespace

void begin() {
  server.on("/", HTTP_GET, [] { serveFile("/index.html"); });
  server.on("/ekran", HTTP_GET, [] { serveFile("/ekran.html"); });
  server.on("/ayar", HTTP_GET, [] { if (auth()) serveFile("/ayar.html"); });
  server.on("/api/durum", HTTP_GET, hStatus);
  server.on("/api/istasyonlar", HTTP_GET, hStations);
  server.on("/api/log", HTTP_GET, hLog);
  server.on("/api/ayar", HTTP_GET, hConfigGet);
  server.on("/api/ayar", HTTP_POST, hConfigPost);
  server.on("/api/telsiz/oku", HTTP_POST, hRadioRead);
  server.on("/api/telsiz/bayrak", HTTP_POST, hRadioFlags);
  server.on("/api/telsiz/ping", HTTP_POST, hRadioPing);
  server.on("/api/yeniden", HTTP_POST, hRestart);
  server.on("/api/fabrika", HTTP_POST, hFactory);
  server.on("/api/guncelle", HTTP_POST, hOtaDone, hOtaUpload);
  server.onNotFound(hNotFound);
  server.begin();
}

void loop() {
  server.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) > 0) ESP.restart();
}

}  // namespace Web
