#include "aprs.h"
#include <math.h>

static bool isCallChar(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
}

bool aprsCallValid(const String& c) {
  if (c.length() < 1 || c.length() > 9) return false;
  int dash = -1;
  for (size_t i = 0; i < c.length(); i++) {
    char ch = c[i];
    if (ch == '-') {
      if (dash >= 0 || i == 0 || i == c.length() - 1) return false;
      dash = i;
    } else if (!isCallChar(ch)) {
      return false;
    }
  }
  return true;
}

// Yol elemanı: çağrı/takma ad (WIDE2-1, qAR, TCPIP ...), sonunda isteğe bağlı '*'
static bool pathElemValid(const String& e) {
  String s = e;
  if (s.endsWith("*")) s.remove(s.length() - 1);
  return aprsCallValid(s);
}

bool tnc2Parse(const String& line, Tnc2& p) {
  int gt = line.indexOf('>');
  if (gt <= 0) return false;
  int colon = line.indexOf(':', gt);
  if (colon < 0) return false;
  p.src = line.substring(0, gt);
  if (!aprsCallValid(p.src)) return false;
  p.npath = 0;
  String hdr = line.substring(gt + 1, colon);
  int start = 0;
  bool first = true;
  while (true) {
    int comma = hdr.indexOf(',', start);
    String part = comma < 0 ? hdr.substring(start) : hdr.substring(start, comma);
    if (first) {
      if (!aprsCallValid(part)) return false;
      p.dst = part;
      first = false;
    } else {
      if (p.npath >= Tnc2::MAX_PATH || !pathElemValid(part)) return false;
      p.path[p.npath++] = part;
    }
    if (comma < 0) break;
    start = comma + 1;
  }
  p.info = line.substring(colon + 1);
  return true;
}

String tnc2Header(const Tnc2& p) {
  String s = p.src + ">" + p.dst;
  for (uint8_t i = 0; i < p.npath; i++) s += "," + p.path[i];
  return s;
}

// ---------------------------------------------------------------- konum çözme
static int dig(char c) { return (c >= '0' && c <= '9') ? c - '0' : (c == ' ' ? 0 : -1); }

// "DDMM.mmN/DDDMM.mmE>" (19 karakter). Belirsizlik boşlukları 0 sayılır.
static bool parseUncompressed(const char* s, size_t n, AprsPos& o) {
  if (n < 19) return false;
  int d[17];
  const int latIdx[6] = {0, 1, 2, 3, 5, 6};
  const int lonIdx[7] = {9, 10, 11, 12, 13, 15, 16};
  for (int i = 0; i < 6; i++) if ((d[i] = dig(s[latIdx[i]])) < 0) return false;
  for (int i = 0; i < 7; i++) if ((d[6 + i] = dig(s[lonIdx[i]])) < 0) return false;
  if (s[4] != '.' || s[14] != '.') return false;
  char ns = s[7], ew = s[17];
  if (ns != 'N' && ns != 'S' && ns != 'n' && ns != 's') return false;
  if (ew != 'E' && ew != 'W' && ew != 'e' && ew != 'w') return false;
  double lat = d[0] * 10 + d[1] + (d[2] * 10 + d[3] + (d[4] * 10 + d[5]) / 100.0) / 60.0;
  double lon = d[6] * 100 + d[7] * 10 + d[8] + (d[9] * 10 + d[10] + (d[11] * 10 + d[12]) / 100.0) / 60.0;
  if (ns == 'S' || ns == 's') lat = -lat;
  if (ew == 'W' || ew == 'w') lon = -lon;
  if (fabs(lat) > 90 || fabs(lon) > 180) return false;
  o.lat = lat;
  o.lon = lon;
  o.tab = s[8];
  o.code = s[18];
  return true;
}

// Sıkıştırılmış konum: tablo + 4 bayt y + 4 bayt x (base91) + kod + cs + T (13 karakter)
static bool parseCompressed(const char* s, size_t n, AprsPos& o) {
  if (n < 10) return false;
  uint32_t y = 0, x = 0;
  for (int i = 0; i < 4; i++) {
    uint8_t a = s[1 + i], b = s[5 + i];
    if (a < 33 || a > 124 || b < 33 || b > 124) return false;
    y = y * 91 + (a - 33);
    x = x * 91 + (b - 33);
  }
  double lat = 90.0 - y / 380926.0;
  double lon = -180.0 + x / 190463.0;
  if (fabs(lat) > 90 || fabs(lon) > 180) return false;
  o.lat = lat;
  o.lon = lon;
  o.tab = s[0];
  o.code = s[9];
  return true;
}

static bool parseBody(const String& info, size_t at, AprsPos& o) {
  if (at >= info.length()) return false;
  const char* s = info.c_str() + at;
  size_t n = info.length() - at;
  char c = s[0];
  if ((c >= '0' && c <= '9') || c == ' ') {
    if (!parseUncompressed(s, n, o)) return false;
    o.comment = n > 19 ? String(s + 19) : String();
  } else {
    if (!parseCompressed(s, n, o)) return false;
    o.comment = n > 13 ? String(s + 13) : String();
  }
  return true;
}

// Mic-E: enlem hedef adreste, boylam bilgi alanında
static bool parseMicE(const Tnc2& p, AprsPos& o) {
  String d = p.dst;
  int dash = d.indexOf('-');
  if (dash >= 0) d = d.substring(0, dash);
  const String& in = p.info;
  if (d.length() < 6 || in.length() < 9) return false;
  int v[6];
  for (int k = 0; k < 6; k++) {
    char c = d[k];
    if (c >= '0' && c <= '9') v[k] = c - '0';
    else if (c >= 'A' && c <= 'J') v[k] = c - 'A';
    else if (c >= 'P' && c <= 'Y') v[k] = c - 'P';
    else if (c == 'K' || c == 'L' || c == 'Z') v[k] = 0;
    else return false;
  }
  bool north = d[3] >= 'P' && d[3] <= 'Z';
  bool lon100 = d[4] >= 'P' && d[4] <= 'Z';
  bool west = d[5] >= 'P' && d[5] <= 'Z';
  double lat = v[0] * 10 + v[1] + (v[2] * 10 + v[3] + (v[4] * 10 + v[5]) / 100.0) / 60.0;
  int ld = (uint8_t)in[1] - 28;
  if (lon100) ld += 100;
  if (ld >= 180 && ld <= 189) ld -= 80;
  else if (ld >= 190 && ld <= 199) ld -= 190;
  int lm = (uint8_t)in[2] - 28;
  if (lm >= 60) lm -= 60;
  int lh = (uint8_t)in[3] - 28;
  if (ld < 0 || ld > 179 || lm < 0 || lh < 0 || lh > 99) return false;
  double lon = ld + (lm + lh / 100.0) / 60.0;
  if (!north) lat = -lat;
  if (west) lon = -lon;
  if (fabs(lat) > 90) return false;
  o.lat = lat;
  o.lon = lon;
  o.code = in[7];
  o.tab = in[8];
  o.comment = in.length() > 9 ? in.substring(9) : String();
  return true;
}

bool aprsDecodePos(const Tnc2& p, AprsPos& o) {
  const String& in = p.info;
  if (in.length() < 1) return false;
  char t = in[0];
  o = AprsPos();
  switch (t) {
    case '!':
    case '=':
      return parseBody(in, 1, o);
    case '/':
    case '@':
      return parseBody(in, 8, o);                 // 7 karakterlik zaman damgası
    case ';': {                                   // nesne: ;AD_______*ZAMANxxKONUM
      if (in.length() < 18) return false;
      o.name = in.substring(1, 10);
      o.name.trim();
      o.object = true;
      if (in[10] == '_') return false;            // silinmiş nesne
      return parseBody(in, 18, o);
    }
    case ')': {                                   // öğe: )AD!KONUM
      int e = -1;
      for (int i = 4; i <= 10 && i < (int)in.length(); i++)
        if (in[i] == '!' || in[i] == '_') { e = i; break; }
      if (e < 0 || in[e] == '_') return false;
      o.name = in.substring(1, e);
      o.object = true;
      return parseBody(in, e + 1, o);
    }
    case '`':
    case '\'':
    case 0x1c:
    case 0x1d:
      return parseMicE(p, o);
    default:
      return false;
  }
}

static String fmtCoord(double v, int degDigits, char pos, char neg) {
  char h = v < 0 ? neg : pos;
  v = fabs(v);
  int d = (int)v;
  double m = round((v - d) * 60.0 * 100.0) / 100.0;
  if (m >= 60.0) { d++; m -= 60.0; }
  char b[16];
  snprintf(b, sizeof b, degDigits == 2 ? "%02d%05.2f%c" : "%03d%05.2f%c", d, m, h);
  return String(b);
}

String aprsLatStr(double lat) { return fmtCoord(lat, 2, 'N', 'S'); }
String aprsLonStr(double lon) { return fmtCoord(lon, 3, 'E', 'W'); }

// UTF-8 Türkçe harfleri ASCII'ye çevirir, kalan ASCII dışı baytları atar (telsiz yalnız ASCII gönderir)
String aprsAscii(const String& in) {
  static const char* const TR[][2] = {{"ç", "c"}, {"Ç", "C"}, {"ğ", "g"}, {"Ğ", "G"}, {"ı", "i"}, {"İ", "I"},
                                      {"ö", "o"}, {"Ö", "O"}, {"ş", "s"}, {"Ş", "S"}, {"ü", "u"}, {"Ü", "U"}};
  String s = in;
  for (auto& t : TR) s.replace(t[0], t[1]);
  String out;
  for (size_t i = 0; i < s.length(); i++)
    if ((uint8_t)s[i] >= 0x20 && (uint8_t)s[i] <= 0x7e) out += s[i];
  return out;
}
