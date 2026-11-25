#include "igate.h"
#include "aprs.h"
#include "aprsis.h"
#include "config.h"
#include "store.h"

namespace IGate {
namespace {

const char* TOCALL = "APZAIG";          // deneysel yazılım tanıtıcısı
const uint32_t DUP_WINDOW_MS = 30000;
const int DUP_N = 32;

struct Dup { uint32_t hash = 0, ms = 0; };
Dup dups[DUP_N];
int dupPos = 0;
uint32_t tBeacon = 0;
bool beaconPending = true;
uint32_t tConnectSeen = 0;

uint32_t fnv(const String& s, uint32_t h = 2166136261u) {
  for (size_t i = 0; i < s.length(); i++) {
    h ^= (uint8_t)s[i];
    h *= 16777619u;
  }
  return h;
}

// aynı gönderen + hedef + bilgi alanı (yol farklı olabilir: doğrudan ve digi üzerinden)
bool isDuplicate(const Tnc2& p) {
  uint32_t h = fnv(p.info, fnv(p.dst, fnv(p.src)));
  uint32_t now = millis();
  for (int i = 0; i < DUP_N; i++)
    if (dups[i].hash == h && dups[i].ms && now - dups[i].ms < DUP_WINDOW_MS) return true;
  dups[dupPos].hash = h;
  dups[dupPos].ms = now;
  dupPos = (dupPos + 1) % DUP_N;
  return false;
}

bool pathBlocked(const Tnc2& p) {
  for (uint8_t i = 0; i < p.npath; i++) {
    String e = p.path[i];
    e.toUpperCase();
    if (e.startsWith("TCPIP") || e.startsWith("TCPXX") || e.startsWith("NOGATE") ||
        e.startsWith("RFONLY"))
      return true;
    if (p.path[i].length() == 3 && p.path[i][0] == 'q' && p.path[i][1] == 'A') return true;
  }
  return false;
}

String trimTo(const String& s, size_t n) {
  String t = s;
  t.trim();
  return t.length() > n ? t.substring(0, n) : t;
}

void updateStation(const Tnc2& p, Source src) {
  AprsPos pos;
  bool hasPos = aprsDecodePos(p, pos);
  String key = (hasPos && pos.object && pos.name.length()) ? pos.name : p.src;
  Station* s = Store::update(key, src);
  if (!s) return;
  if (hasPos) {
    s->hasPos = true;
    s->lat = pos.lat;
    s->lon = pos.lon;
    s->tab = pos.tab;
    s->code = pos.code;
    s->object = pos.object;
    strlcpy(s->comment, trimTo(pos.comment, sizeof(s->comment) - 1).c_str(), sizeof s->comment);
  } else if (p.info.length() && p.info[0] == '>') {   // durum paketi
    strlcpy(s->comment, trimTo(p.info.substring(1), sizeof(s->comment) - 1).c_str(), sizeof s->comment);
  }
  if (src == SRC_RF) {
    String path;
    bool viaDigi = false;
    for (uint8_t i = 0; i < p.npath; i++) {
      if (i) path += ',';
      path += p.path[i];
      if (p.path[i].endsWith("*")) viaDigi = true;
    }
    s->direct = !viaDigi;
    strlcpy(s->path, path.c_str(), sizeof s->path);
  }
}

Result gate(const Tnc2& pin, String& out) {
  if (!cfg.gateOn) return R_OFF;
  if (pin.info.length() == 0) return R_INVALID;
  if (pathBlocked(pin)) return R_NOGATE;
  if (pin.info[0] == '?') return R_QUERY;

  Tnc2 inner;
  const Tnc2* p = &pin;
  if (pin.info[0] == '}') {                // üçüncü taraf: iç paket aktarılır
    if (!tnc2Parse(pin.info.substring(1), inner)) return R_THIRD;
    if (pathBlocked(inner) || inner.info.length() == 0) return R_THIRD;
    p = &inner;
  }
  if (!AprsIs::verified()) return R_NOCONN;
  if (isDuplicate(*p)) return R_DUP;
  out = tnc2Header(*p) + ",qAR," + cfg.call + ":" + p->info;
  if (out.length() > 510) out = out.substring(0, 510);
  return R_GATED;
}

}  // namespace

bool positionSet() { return !(cfg.lat == 0 && cfg.lon == 0); }

String beaconText() {
  return cfg.call + ">" + TOCALL + ",TCPIP*:!" + aprsLatStr(cfg.lat) + cfg.symTable +
         aprsLonStr(cfg.lon) + cfg.symCode + cfg.comment;
}

uint32_t lastBeaconMs() { return tBeacon; }

void begin() {}

void handleRfLine(const String& line) {
  Store::stats.rfRx++;
  Tnc2 p;
  if (!tnc2Parse(line, p)) {
    Store::stats.invalid++;
    Store::log(K_RF, R_INVALID, line);
    return;
  }
  updateStation(p, SRC_RF);
  if (p.info.length() && p.info[0] == '}') {
    Tnc2 in;
    if (tnc2Parse(p.info.substring(1), in)) updateStation(in, SRC_RF);
  }
  String out;
  Result r = gate(p, out);
  switch (r) {
    case R_GATED:
      if (AprsIs::send(out)) Store::stats.gated++;
      else {
        r = R_NOCONN;
        Store::stats.notGated++;
      }
      break;
    case R_DUP: Store::stats.dup++; break;
    case R_NOGATE:
    case R_QUERY:
    case R_THIRD: Store::stats.filtered++; break;
    case R_INVALID: Store::stats.invalid++; break;
    default: Store::stats.notGated++; break;
  }
  Store::log(K_RF, r, line);
}

void handleIsLine(const String& line) {
  Tnc2 p;
  if (!tnc2Parse(line, p)) return;
  updateStation(p, SRC_IS);
}

void loop() {
  // beacon: bağlantı doğrulandıktan ~10 s sonra, sonra her beaconMin dakikada
  if (!AprsIs::verified()) {
    tConnectSeen = 0;
    return;
  }
  if (!tConnectSeen) {
    tConnectSeen = millis();
    beaconPending = true;
  }
  if (!positionSet() || cfg.beaconMin == 0) return;
  uint32_t now = millis();
  bool due = beaconPending ? (now - tConnectSeen > 10000)
                           : (now - tBeacon >= (uint32_t)cfg.beaconMin * 60000UL);
  if (!due) return;
  String b = beaconText();
  if (AprsIs::send(b)) {
    tBeacon = now;
    beaconPending = false;
    Store::stats.beacons++;
    Store::log(K_BEACON, R_SENT, b);
    Tnc2 p;
    if (tnc2Parse(b, p)) updateStation(p, SRC_IS);
  }
}

}  // namespace IGate
