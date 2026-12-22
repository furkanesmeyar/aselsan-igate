#include "objects.h"
#include <Preferences.h>
#include <time.h>
#include "aprs.h"
#include "aprsis.h"
#include "config.h"
#include "igate.h"
#include "radio.h"
#include "store.h"

namespace Objects {
namespace {

const char* TOCALL = IGATE_TOCALL;      // platformio.ini [igate] tocall
const uint32_t BOOT_DELAY_MS = 30000, STAGGER_MS = 15000;

Obj objs[MAX_OBJ];
int n = 0;
uint32_t lastIs[MAX_OBJ], lastRf[MAX_OBJ];
bool kickIs[MAX_OBJ], kickRf[MAX_OBJ];
uint32_t tCheck = 0;
Preferences prefs;

void save() {
  prefs.begin("nesne", false);
  prefs.putUChar("v", 1);
  prefs.putUChar("n", (uint8_t)n);
  if (n) prefs.putBytes("liste", objs, sizeof(Obj) * n);
  else prefs.remove("liste");
  prefs.end();
}

void load() {
  prefs.begin("nesne", true);
  n = 0;
  if (prefs.getUChar("v", 0) == 1) {
    int k = prefs.getUChar("n", 0);
    if (k > 0 && k <= MAX_OBJ && prefs.getBytesLength("liste") == sizeof(Obj) * k) {
      prefs.getBytes("liste", objs, sizeof(Obj) * k);
      n = k;
    }
  }
  prefs.end();
  for (int i = 0; i < MAX_OBJ; i++) {
    lastIs[i] = lastRf[i] = 0;
    kickIs[i] = kickRf[i] = false;
  }
}

String isLine(const String& info) { return cfg.call + ">" + TOCALL + ",TCPIP*:" + info; }

// Nesne paketini istenen yollara gönderir. Dönüş: en az biri gönderildi / kuyruğa alındı
bool emit(const Obj& o, bool killed, bool is, bool rf) {
  String info = packet(o, killed);
  const char* ne = killed ? "Nesne silindi: " : "Nesne: ";
  bool any = false;
  if (is) {
    if (AprsIs::verified() && AprsIs::send(isLine(info))) {
      Store::log(K_BEACON, R_SENT, String(ne) + isLine(info));
      Store::stats.beacons++;
      any = true;
    } else {
      Store::log(K_BEACON, R_NOCONN, String(ne) + info);
    }
  }
  if (rf) {
    if (Radio::txQueue(info, IGate::TX_TAG_OBJECT)) {   // sonucu IGate günlüğe yazar
      any = true;
    } else {
      Store::log(K_TX, R_TX_LIMIT, String(ne) + info);
    }
  }
  IGate::ownObject(isLine(info), killed);
  return any;
}

bool due(uint32_t last, bool kick, const Obj& o, int i, uint32_t now) {
  if (kick) return true;
  if (!o.everyMin) return false;
  if (!last) return now > BOOT_DELAY_MS + (uint32_t)i * STAGGER_MS;
  return now - last >= (uint32_t)o.everyMin * 60000UL;
}

bool nameOk(const String& s) {
  if (s.length() == 0 || s.length() > OBJ_NAME_MAX || s[0] == ' ') return false;
  for (size_t i = 0; i < s.length(); i++)
    if ((uint8_t)s[i] < 0x20 || (uint8_t)s[i] > 0x7e) return false;
  return true;
}

bool symOk(char t, char c) {
  bool tabOk = t == '/' || t == '\\' || (t >= '0' && t <= '9') || (t >= 'A' && t <= 'Z');
  return tabOk && c >= 0x21 && c <= 0x7e;
}

void shiftOut(int i) {
  for (int k = i; k < n - 1; k++) {
    objs[k] = objs[k + 1];
    lastIs[k] = lastIs[k + 1];
    lastRf[k] = lastRf[k + 1];
    kickIs[k] = kickIs[k + 1];
    kickRf[k] = kickRf[k + 1];
  }
  n--;
  objs[n] = Obj();
  lastIs[n] = lastRf[n] = 0;
  kickIs[n] = kickRf[n] = false;
}

}  // namespace

bool timeValid() { return time(nullptr) > 1700000000; }

String packet(const Obj& o, bool killed) {
  char name[OBJ_NAME_MAX + 1];
  snprintf(name, sizeof name, "%-9s", o.name);
  char ts[8] = "111111z";                       // zaman bilinmiyorsa yaygın yer tutucu
  if (timeValid()) {
    time_t t = time(nullptr);
    struct tm g;
    gmtime_r(&t, &g);
    snprintf(ts, sizeof ts, "%02d%02d%02dz", g.tm_mday, g.tm_hour, g.tm_min);
  }
  return String(";") + name + (killed ? '_' : '*') + ts + aprsLatStr(o.lat) + o.tab + aprsLonStr(o.lon) +
         o.code + o.comment;
}

void begin() {
  load();
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");   // WiFi gelince SNTP kendisi dener
}

void loop() {
  uint32_t now = millis();
  if (now - tCheck < 1000) return;
  tCheck = now;
  for (int i = 0; i < n; i++) {
    const Obj& o = objs[i];
    if (!o.on) {
      kickIs[i] = kickRf[i] = false;
      continue;
    }
    bool is = o.toIs && AprsIs::verified() && due(lastIs[i], kickIs[i], o, i, now);
    bool rf = o.toRf && due(lastRf[i], kickRf[i], o, i, now);
    if (!is && !rf) continue;
    emit(o, false, is, rf);
    if (is) {
      lastIs[i] = now | 1;
      kickIs[i] = false;
    }
    if (rf) {
      lastRf[i] = now | 1;
      kickRf[i] = false;
    }
    return;                                     // turda bir nesne: RF kuyruğu ve APRS-IS yığılmasın
  }
}

int count() { return n; }
const Obj& at(int i) { return objs[i]; }
uint32_t lastIsMs(int i) { return i >= 0 && i < n ? lastIs[i] : 0; }
uint32_t lastRfMs(int i) { return i >= 0 && i < n ? lastRf[i] : 0; }

bool put(int i, const Obj& in, String& err) {
  if (i >= n) {
    err = "Nesne bulunamadı";
    return false;
  }
  if (i < 0 && n >= MAX_OBJ) {
    err = "En çok " + String(MAX_OBJ) + " nesne";
    return false;
  }
  Obj o = in;
  String name = o.name;
  name.trim();
  if (!nameOk(name)) {
    err = "Ad 1-9 karakter, yalnız ASCII (Türkçe harf yok) olmalı";
    return false;
  }
  for (int k = 0; k < n; k++)
    if (k != i && name.equalsIgnoreCase(objs[k].name)) {
      err = "Bu adda bir nesne zaten var";
      return false;
    }
  if (fabs(o.lat) > 90 || fabs(o.lon) > 180 || (o.lat == 0 && o.lon == 0)) {
    err = "Konum geçersiz";
    return false;
  }
  if (!symOk(o.tab, o.code)) {
    err = "Sembol geçersiz";
    return false;
  }
  if (o.everyMin != 0 && (o.everyMin < 10 || o.everyMin > 1440)) {
    err = "Aralık 10-1440 dakika olmalı (0 = yalnız elle)";
    return false;
  }
  strlcpy(o.name, name.c_str(), sizeof o.name);
  String c = aprsAscii(o.comment);
  c.trim();
  strlcpy(o.comment, c.substring(0, OBJ_COMMENT_MAX).c_str(), sizeof o.comment);

  if (i >= 0) {
    const Obj& old = objs[i];
    // ad değişti ya da kapatıldı / yol kaldırıldı: eskisi haritalardan silinsin
    bool renamed = strcmp(old.name, o.name) != 0;
    if (old.on && (renamed || !o.on || (old.toIs && !o.toIs) || (old.toRf && !o.toRf))) {
      bool killIs = old.toIs && (renamed || !o.on || !o.toIs);
      bool killRf = old.toRf && (renamed || !o.on || !o.toRf);
      emit(old, true, killIs, killRf);
    }
  } else {
    i = n++;
  }
  objs[i] = o;
  lastIs[i] = lastRf[i] = 0;
  kickIs[i] = o.on && o.toIs;                   // kaydedince hemen gönder
  kickRf[i] = o.on && o.toRf;
  save();
  Store::log(K_SYS, R_INFO, String("Nesne kaydedildi: ") + o.name);
  return true;
}

bool remove(int i, String& err) {
  if (i < 0 || i >= n) {
    err = "Nesne bulunamadı";
    return false;
  }
  const Obj& o = objs[i];
  if (o.on) emit(o, true, o.toIs, o.toRf);
  else IGate::ownObject(isLine(packet(o, true)), true);
  Store::log(K_SYS, R_INFO, String("Nesne silindi: ") + o.name);
  shiftOut(i);
  save();
  return true;
}

bool sendNow(int i, String& err) {
  if (i < 0 || i >= n) {
    err = "Nesne bulunamadı";
    return false;
  }
  const Obj& o = objs[i];
  if (!o.on || (!o.toIs && !o.toRf)) {
    err = "Nesne kapalı ya da gönderim yolu seçilmemiş";
    return false;
  }
  if (o.toIs && !AprsIs::verified() && !o.toRf) {
    err = "APRS-IS bağlı değil";
    return false;
  }
  kickIs[i] = o.toIs;
  kickRf[i] = o.toRf;
  return true;
}

}  // namespace Objects
