#include "digi.h"
#include "afsk.h"
#include "ax25digi.h"
#include "config.h"
#include "igate.h"
#include "radio.h"
#include "store.h"

namespace Digi {
namespace {

// Aynı paketi hem telsiz hem ESP'nin yazılım çözücüsü çözebilir: ikinci gelen atılır.
// Anahtar: gönderen>hedef + bilginin ilk 60 karakteri (yol / satır sonu biçimi farklı olabilir;
// telsiz 140 bayttan uzun çerçeveyi kısaltır).
struct Seen {
  uint32_t h = 0, ms = 0;
  uint8_t via = 0;                    // 1 telsiz, 2 ESP, 3 ikisi de
};
Seen seen[16];
uint8_t seenPos = 0;

}  // namespace

uint32_t lineKey(const String& line) {
  int c = line.indexOf(':');
  if (c < 0) return 0;
  int e = line.indexOf(',');
  if (e < 0 || e > c) e = c;
  uint32_t h = 2166136261u;
  auto mix = [&](char ch) { h = (h ^ (uint8_t)ch) * 16777619u; };
  for (int i = 0; i < e; i++) mix(line[i]);
  mix(':');
  for (int i = c + 1; i < (int)line.length() && i < c + 61; i++) mix(line[i]);
  return h | 1;
}

namespace {
bool radioAlsoHeard(uint32_t h) {
  for (const Seen& s : seen)
    if (s.ms && s.h == h && s.via != 2 && millis() - s.ms < 30000) return true;
  return false;
}

}  // namespace

bool firstCopy(const String& line, uint8_t via) {
  uint32_t h = lineKey(line);
  if (!h) return true;
  uint32_t now = millis();
  for (Seen& s : seen) {
    if (s.ms && s.h == h && now - s.ms < 10000 && s.via != via) {
      if (s.via != 3) Store::stats.rxBoth++;
      s.via = 3;
      return false;
    }
  }
  seen[seenPos].h = h;
  seen[seenPos].ms = now | 1;
  seen[seenPos].via = via;
  seenPos = (seenPos + 1) % (sizeof seen / sizeof seen[0]);
  return true;
}

namespace {

// ESP destekli digi: yazılım çözücünün çözdüğü paket DIGI_WAIT_MS bekletilir; bu sürede telsiz de
// aynı paketi seri porttan verirse (kendisi çözdü, DG'si kendisi tekrarlar) bırakılır. Telsizin
// satırı ancak "APRS IG" açıkken gelir.
const uint32_t DIGI_WAIT_MS = 2000;
struct DigiWait {
  uint8_t f[Afsk::MAX_FRAME];
  uint16_t n = 0;
  uint32_t key = 0, due = 0;
  bool used = false;
};
DigiWait digiWait[3];
struct DigiDone { uint32_t k = 0, ms = 0; };
DigiDone digiDone[8];
uint8_t digiDonePos = 0;
// ESP'nin çözüp tekrarlamadığı paket: nedeni günlüğe (sahada "neden tekrarlamadı" görülsün)
void skipped(const uint8_t* f, size_t n, const char* why, Result r = R_INFO) {
  static char line[400];
  int k = Afsk::toTnc2(f, n, line, sizeof line);
  String s = String("ESP digi tekrarlamadı (") + why + ")";
  if (k > 0) s += String(": ") + line;
  Store::log(K_SYS, r, s);
}

void digiSend(const uint8_t* f, size_t n) {
  const Radio::Info& ri = Radio::info();
  if (ri.flagsValid && !(ri.flags & Radio::F_DG)) return skipped(f, n, "telsizde APRS DG kapalı", R_WARN);
  String call = cfg.digiCall.length() ? cfg.digiCall : (ri.valid ? ri.call : cfg.radioCall);
  uint8_t my[7];
  if (!call.length() || !Ax25Digi::encodeCall(call.c_str(), my))
    return skipped(f, n, "telsizin çağrısı bilinmiyor: Ayarlar'da 'Telsizden oku' yapın ya da digi çağrısını yazın", R_WARN);
  uint8_t out[Ax25Digi::MAX_OUT + 2];
  const char* why = nullptr;
  int k = Ax25Digi::rewrite(f, n, my, out, sizeof out, &why);
  if (k < 0) return skipped(f, n, why ? why : "kural dışı");
  uint32_t dk = Ax25Digi::dupKey(f, n), now = millis();
  for (const DigiDone& d : digiDone)
    if (d.ms && d.k == dk && now - d.ms < 30000) return skipped(f, n, "son 30 s'de tekrarlandı");
  if (!Radio::txQueueRaw(out, k, IGate::TX_TAG_DIGI)) {
    Store::log(K_TX, R_TX_LIMIT, "ESP digi: telsiz kuyruğu dolu");
    return;
  }
  digiDone[digiDonePos].k = dk;
  digiDone[digiDonePos].ms = now | 1;
  digiDonePos = (digiDonePos + 1) % (sizeof digiDone / sizeof digiDone[0]);
  Store::stats.espDigi++;
}

}  // namespace

void schedule(const uint8_t* f, size_t n, uint32_t key) {
  if (!cfg.digiOn || n > sizeof digiWait[0].f) return;
  for (DigiWait& w : digiWait) {
    if (w.used) continue;
    memcpy(w.f, f, n);
    w.n = (uint16_t)n;
    w.key = key;
    w.due = millis() + DIGI_WAIT_MS;
    w.used = true;
    return;
  }
}

void loop() {
  for (DigiWait& w : digiWait) {
    if (!w.used || (int32_t)(millis() - w.due) < 0) continue;
    w.used = false;
    if (!cfg.digiOn) continue;
    if (radioAlsoHeard(w.key)) skipped(w.f, w.n, "telsiz de çözdü; telsizin kendi DG'si tekrarlar");
    else digiSend(w.f, w.n);
  }
}


}  // namespace Digi
