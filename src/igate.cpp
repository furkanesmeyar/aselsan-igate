#include "igate.h"
#include "afsk.h"
#include "aprs.h"
#include "aprsis.h"
#include "config.h"
#include "leds.h"
#include "radio.h"
#include "store.h"

namespace IGate {
namespace {

const char* TOCALL = IGATE_TOCALL;      // platformio.ini [igate] tocall
const uint32_t DUP_WINDOW_MS = 30000;
const int DUP_N = 48;
const uint32_t HEARD_MS = 30UL * 60000;  // gönderenin konumunu takip süresi

// RF'e gönderilen satırın türü (Radio kuyruğundaki etiket)
enum : uint8_t { TAG_MSG = 1, TAG_POS = 2, TAG_BEACON = 3, TAG_MANUAL = 4, TAG_FWD = 6 };   // 5: nesne

struct Dup { uint32_t hash = 0, ms = 0; };
Dup dups[DUP_N];
int dupPos = 0;
uint32_t tBeacon = 0;
bool beaconPending = true;
uint32_t tConnectSeen = 0;
uint32_t tRfBeacon = 0;

// IS -> RF hız sınırı: en çok 6 paket art arda, sonra 10 s'de bir
const float TOK_MAX = 6, TOK_MS = 10000;
float tokens = TOK_MAX;
uint32_t tTok = 0;

// Mesajı RF'e aktarılan gönderenin bir sonraki konum paketi de (30 dk içinde) bir kez aktarılır,
// alıcı mesajın kimden geldiğini haritada görsün
struct Follow { char call[10] = {0}; uint32_t ms = 0; };
Follow follow[8];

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

uint32_t heardMs() { return (uint32_t)constrain(cfg.txHeardMin, 5, 180) * 60000UL; }

bool heardOnRf(const String& call) {
  const Station* s = Store::find(call);
  return s && s->lastRfMs && millis() - s->lastRfMs < heardMs();
}

double distKm(double la1, double lo1, double la2, double lo2) {
  const double r = M_PI / 180;
  double a = sin((la2 - la1) * r / 2), b = sin((lo2 - lo1) * r / 2);
  double h = a * a + cos(la1 * r) * cos(la2 * r) * b * b;
  return 2 * 6371.0 * asin(sqrt(h));
}

// IS -> RF alıcısı uygun mu: süre, doğrudan duyulma, uzaklık. why: günlük için neden
bool rfTargetOk(const String& call, String& why) {
  const Station* s = Store::find(call);
  if (!s || !s->lastRfMs || millis() - s->lastRfMs >= heardMs()) return false;   // sessizce: RF'te yok
  if (cfg.txDirectOnly && !s->direct) {
    why = "alıcı yalnız digi üzerinden duyuldu";
    return false;
  }
  // konumu bilinmeyen alıcı RF'te duyulduğu için yakın sayılır
  if (cfg.txMaxKm && s->hasPos && positionSet()) {
    double km = distKm(cfg.lat, cfg.lon, s->lat, s->lon);
    if (km > cfg.txMaxKm) {
      why = "alıcı " + String((int)km) + " km uzakta (sınır " + String(cfg.txMaxKm) + " km)";
      return false;
    }
  }
  return true;
}

// Aktarma listesi: aynı paketi (gönderen + bilgi) rfFwdMin dakika içinde yeniden gönderme
// (uyarı nesneleri APRS-IS'te birkaç dakikada bir tekrarlanır; değişen paket hemen gider)
struct FwdSeen { uint32_t h = 0, ms = 0; };
FwdSeen fwdSeen[24];
uint8_t fwdPos = 0;

// liste öğesi: "ÇAĞRI" (her SSID) ya da "ÇAĞRI-SSID"
bool fwdListed(const String& src) {
  const String& l = cfg.rfFwdCalls;
  int i = 0;
  while (i < (int)l.length()) {
    int j = l.indexOf(',', i);
    if (j < 0) j = l.length();
    String e = l.substring(i, j);
    i = j + 1;
    if (!e.length()) continue;
    if (src.equalsIgnoreCase(e)) return true;
    if (e.indexOf('-') < 0 && src.length() > e.length() && src[e.length()] == '-' &&
        src.substring(0, e.length()).equalsIgnoreCase(e))
      return true;
  }
  return false;
}

bool takeToken();

void fwdToRf(const Tnc2& p) {
  uint32_t h = fnv(p.info, fnv(p.src));
  uint32_t now = millis(), win = (uint32_t)constrain(cfg.rfFwdMin, 1, 1440) * 60000UL;
  for (const FwdSeen& f : fwdSeen)
    if (f.ms && f.h == h && now - f.ms < win) return;
  String head = "}" + p.src + ">" + p.dst + ",TCPIP," + cfg.call + "*:";
  String info = aprsAscii(p.info);                    // telsiz yalnız ASCII gönderir (Türkçe harf -> ASCII)
  size_t room = head.length() < Radio::TX_MAX_INFO ? Radio::TX_MAX_INFO - head.length() : 0;
  bool cut = info.length() > room;
  if (cut) info = info.substring(0, room);
  String out = head + info;
  if (!Radio::txValid(out)) {
    Store::log(K_TX, R_TX_LONG, "IS→RF liste (gönderilemez karakter / uzunluk): " + p.src + ">" + p.dst + ":" + p.info);
    return;
  }
  if (!takeToken() || !Radio::txQueue(out, TAG_FWD)) {
    Store::log(K_TX, R_TX_LIMIT, "IS→RF liste: " + out);
    return;
  }
  fwdSeen[fwdPos].h = h;
  fwdSeen[fwdPos].ms = now | 1;
  fwdPos = (fwdPos + 1) % (sizeof fwdSeen / sizeof fwdSeen[0]);
  if (cut) Store::log(K_TX, R_INFO, "IS→RF liste: telsizin 115 karakter sınırı için kısaltıldı: " + p.src + ">" + p.dst + ":" + p.info);
  Store::stats.isToRf++;
}

bool takeToken() {
  uint32_t now = millis();
  tokens = min(TOK_MAX, tokens + (now - tTok) / TOK_MS);
  tTok = now;
  if (tokens < 1) return false;
  tokens -= 1;
  return true;
}

int followFind(const String& call) {
  for (int i = 0; i < 8; i++)
    if (follow[i].ms && millis() - follow[i].ms < HEARD_MS && call.equalsIgnoreCase(follow[i].call)) return i;
  return -1;
}

void followAdd(const String& call) {
  int k = followFind(call);
  if (k < 0) {
    k = 0;
    for (int i = 1; i < 8; i++)
      if ((int32_t)(follow[i].ms - follow[k].ms) < 0) k = i;
  }
  strlcpy(follow[k].call, call.c_str(), sizeof follow[k].call);
  follow[k].ms = millis() | 1;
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

// APRS-IS -> RF. Bilinen iGate kuralları:
//  - yalnız mesajlar (:ALICI    :metin), alıcı son 30 dk içinde RF'te duyulmuşsa
//  - gönderen RF'te duyuluyorsa aktarılmaz (alıcı onu zaten doğrudan duyar)
//  - TCPXX / NOGATE / RFONLY / qAX yollu paketler aktarılmaz
//  - mesajı aktarılan gönderenin sonraki konum paketi bir kez aktarılır
//  - üçüncü taraf biçimi: }GÖNDEREN>HEDEF,TCPIP,IGATE*:bilgi
//  - aktarma listesindeki istasyonların her paketi (mesaj kurallarından bağımsız; aynısı rfFwdMin dk'da bir)
void isToRf(const Tnc2& p) {
  if (!callIsSet() || p.info.length() == 0) return;
  for (uint8_t i = 0; i < p.npath; i++) {
    String e = p.path[i];
    e.toUpperCase();
    if (e.startsWith("TCPXX") || e.startsWith("NOGATE") || e.startsWith("RFONLY") || e == "QAX") return;
  }
  if (p.src.equalsIgnoreCase(cfg.call) || p.src.equalsIgnoreCase(Radio::info().call)) return;
  if (heardOnRf(p.src)) return;
  if (cfg.rfFwdCalls.length() && fwdListed(p.src)) {
    fwdToRf(p);
    return;
  }
  if (!cfg.txOn) return;

  uint8_t tag;
  int fi = -1;
  if (p.info[0] == ':' && p.info.length() >= 11 && p.info[10] == ':') {
    String to = p.info.substring(1, 10);
    to.trim();
    if (to.equalsIgnoreCase(cfg.call)) return;
    String why;
    if (!rfTargetOk(to, why)) {
      if (why.length()) Store::log(K_TX, R_TX_LIMIT, "IS→RF aktarılmadı (" + why + "): " + p.src + ">" + p.dst + ":" + p.info);
      return;
    }
    tag = TAG_MSG;
  } else {
    fi = followFind(p.src);
    if (fi < 0) return;
    AprsPos pos;
    if (!aprsDecodePos(p, pos) || pos.object) return;
    tag = TAG_POS;
  }
  if (isDuplicate(p)) return;

  String out = "}" + p.src + ">" + p.dst + ",TCPIP," + cfg.call + "*:" + p.info;
  const char* what = tag == TAG_MSG ? "IS→RF mesaj: " : "IS→RF konum: ";
  if (!Radio::txValid(out)) {
    Store::log(K_TX, R_TX_LONG, String(what) + out);
    return;
  }
  if (!takeToken() || !Radio::txQueue(out, tag)) {
    Store::log(K_TX, R_TX_LIMIT, String(what) + out);
    return;
  }
  if (fi >= 0) follow[fi].ms = 0;
  if (tag == TAG_MSG) followAdd(p.src);
  Store::stats.isToRf++;
}

void onTxResult(uint8_t tag, const String& info, Radio::TxResult r) {
  if (r == Radio::TX_OK) Leds::pulse(Leds::L_TX, 400);
  Result res = r == Radio::TX_OK      ? R_TX_OK
               : r == Radio::TX_ERR   ? R_TX_ERR
               : r == Radio::TX_GAVEUP ? R_TX_BUSY
                                       : R_TX_NOREPLY;
  if (tag == TX_TAG_DIGI) {                // onaltılık çerçeve -> okunur satır
    uint8_t f[140];
    size_t n = 0;
    for (size_t i = 0; i + 1 < info.length() && n < sizeof f; i += 2)
      f[n++] = (uint8_t)strtoul(info.substring(i, i + 2).c_str(), nullptr, 16);
    char t[400];
    String s = Afsk::toTnc2(f, n, t, sizeof t) > 0 ? String(t) : info;
    if (r == Radio::TX_NOREPLY) s += " (telsiz cevap vermedi: yazılımı AT V0-38'den eski mi, APRS ekranında mı?)";
    Store::log(K_TX, res, "ESP digi: " + s);
    return;
  }
  const char* what = tag == TAG_MSG      ? "IS→RF mesaj: "
                     : tag == TAG_POS    ? "IS→RF konum: "
                     : tag == TAG_BEACON ? "RF beacon: "
                     : tag == TX_TAG_OBJECT ? "Nesne: "
                     : tag == TAG_FWD    ? "IS→RF liste: "
                                         : "Deneme: ";
  Store::log(K_TX, res, String(what) + info);
}

void rfBeaconLoop() {
  if (!cfg.rfBeaconMin || !positionSet()) return;
  uint32_t now = millis();
  bool due = tRfBeacon ? now - tRfBeacon >= (uint32_t)cfg.rfBeaconMin * 60000UL : now > 120000;
  if (!due) return;
  tRfBeacon = now | 1;
  String b = "!" + aprsLatStr(cfg.lat) + cfg.symTable + aprsLonStr(cfg.lon) + cfg.symCode + aprsAscii(cfg.comment);
  if (b.length() > Radio::TX_MAX_INFO) b = b.substring(0, Radio::TX_MAX_INFO);
  if (Radio::txQueue(b, TAG_BEACON)) Store::stats.rfBeacons++;
  else Store::log(K_TX, R_TX_LIMIT, "RF beacon: " + b);
}

}  // namespace

String fwdFilter() {
  String f;
  const String& l = cfg.rfFwdCalls;
  int i = 0;
  while (i < (int)l.length()) {
    int j = l.indexOf(',', i);
    if (j < 0) j = l.length();
    String e = l.substring(i, j);
    i = j + 1;
    if (!e.length()) continue;
    f += "/" + e;
    if (e.indexOf('-') < 0) f += "/" + e + "-*";
  }
  return f.length() ? "b" + f : String();
}

bool fwdListNormalize(const String& in, String& out, String& err) {
  out = "";
  String cur;
  int n = 0;
  for (size_t i = 0; i <= in.length(); i++) {
    char c = i < in.length() ? in[i] : ',';
    if (c == ',' || c == ' ' || c == ';' || c == '\n' || c == '\r' || c == '\t') {
      if (!cur.length()) continue;
      cur.toUpperCase();
      int d = cur.indexOf('-');
      String base = d < 0 ? cur : cur.substring(0, d);
      bool ok = base.length() >= 3 && base.length() <= 6 && cur.length() <= 9;
      for (size_t k = 0; ok && k < base.length(); k++) ok = isalnum((unsigned char)base[k]);
      if (ok && d >= 0) {
        String s = cur.substring(d + 1);
        ok = s.length() >= 1 && s.length() <= 2 && s.toInt() >= 0 && s.toInt() <= 15 && isdigit((unsigned char)s[0]);
      }
      if (!ok) {
        err = "Aktarma listesinde geçersiz çağrı: " + cur;
        return false;
      }
      if (++n > 10) {
        err = "Aktarma listesine en çok 10 çağrı yazılabilir";
        return false;
      }
      if (out.length()) out += ",";
      out += cur;
      cur = "";
    } else {
      cur += c;
    }
  }
  return true;
}

bool txManual(const String& info, String& err) {
  if (!Radio::txValid(info)) {
    err = "Bilgi alanı 1-115 karakter, yalnız ASCII (Türkçe harf yok) olmalı";
    return false;
  }
  if (!Radio::txQueue(info, TAG_MANUAL)) {
    err = "Gönderim kuyruğu dolu";
    return false;
  }
  return true;
}

uint32_t lastRfBeaconMs() { return tRfBeacon; }

void ownObject(const String& tnc2, bool killed) {
  Tnc2 p;
  if (!tnc2Parse(tnc2, p) || p.info.length() < 11) return;
  String name = p.info.substring(1, 10);
  name.trim();
  if (killed) {
    Store::remove(name);
    return;
  }
  updateStation(p, SRC_IS);
  if (Station* s = Store::find(name)) s->own = true;
}

bool positionSet() { return !(cfg.lat == 0 && cfg.lon == 0); }

String beaconText() {
  return cfg.call + ">" + TOCALL + ",TCPIP*:!" + aprsLatStr(cfg.lat) + cfg.symTable +
         aprsLonStr(cfg.lon) + cfg.symCode + cfg.comment;
}

uint32_t lastBeaconMs() { return tBeacon; }

void begin() { Radio::onTx(onTxResult); }

void handleRfLine(const String& line, uint8_t via) {
  Store::stats.rfRx++;
  Tnc2 p;
  if (!tnc2Parse(line, p)) {
    Store::stats.invalid++;
    Store::log(K_RF, R_INVALID, line, via);
    return;
  }
  updateStation(p, SRC_RF);
  if (p.info.length() && p.info[0] == '}') {
    Tnc2 in;
    // TCPIP içeren iç paket internetten RF'e aktarılmıştır: göndereni RF'te duyulmuş sayılmaz
    if (tnc2Parse(p.info.substring(1), in) && !pathBlocked(in)) updateStation(in, SRC_RF);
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
  Store::log(K_RF, r, line, via);
}

void handleIsLine(const String& line) {
  Tnc2 p;
  if (!tnc2Parse(line, p)) return;
  updateStation(p, SRC_IS);
  isToRf(p);
}

void loop() {
  rfBeaconLoop();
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
