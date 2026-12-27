#include "ax25digi.h"
#include <string.h>

namespace Ax25Digi {
namespace {

// 6 karakter + SSID (H / son adres / ayrılmış bitler hariç)
bool sameCall(const uint8_t* a, const uint8_t* b) {
  for (int i = 0; i < 6; i++)
    if ((a[i] & 0xFE) != (b[i] & 0xFE)) return false;
  return (a[6] & 0x1E) == (b[6] & 0x1E);
}

// adresler bitince: bilgi alanının başı (denetim + PID sonrası); geçersizse -1
int infoStart(const uint8_t* f, size_t n) {
  for (size_t a = 0; (a + 1) * 7 <= n && a < 10; a++)
    if (f[a * 7 + 6] & 1) return (a + 1) * 7 + 2 <= n ? (int)((a + 1) * 7 + 2) : -1;
  return -1;
}

const char* say(const char** why, const char* s) {
  if (why) *why = s;
  return s;
}

}  // namespace

bool encodeCall(const char* call, uint8_t out[7]) {
  size_t i = 0;
  for (; i < 6 && call[i] && call[i] != '-'; i++) {
    char c = call[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
    out[i] = (uint8_t)(c << 1);
  }
  if (i == 0) return false;
  size_t len = i;
  for (; i < 6; i++) out[i] = ' ' << 1;
  int ssid = 0;
  if (call[len] == '-') {
    const char* s = call + len + 1;
    if (!*s || strlen(s) > 2) return false;
    for (const char* p = s; *p; p++) {
      if (*p < '0' || *p > '9') return false;
      ssid = ssid * 10 + (*p - '0');
    }
    if (ssid > 15) return false;
  } else if (call[len]) {
    return false;                                   // 6 karakterden uzun
  }
  out[6] = (uint8_t)(0x60 | (ssid << 1));
  return true;
}

uint32_t dupKey(const uint8_t* f, size_t n) {
  uint32_t h = 2166136261u;
  auto mix = [&](uint8_t b) { h = (h ^ b) * 16777619u; };
  for (size_t i = 0; i < 14 && i < n; i++) mix((i == 6 || i == 13) ? (f[i] & 0x1E) : f[i]);
  int p = infoStart(f, n);
  if (p >= 0)
    for (size_t i = p; i < n; i++) mix(f[i]);
  return h;
}

int rewrite(const uint8_t* f, size_t n, const uint8_t my[7], uint8_t* out, size_t cap, const char** why) {
  if (n < 16) return say(why, "çerçeve kısa"), -1;
  if (n > MAX_IN) return say(why, "çerçeve uzun"), -1;
  if (sameCall(f + 7, my)) return say(why, "kendi paketi"), -1;
  if (f[13] & 1) return say(why, "yol yok"), -1;    // gönderen son adres: yolsuz paket

  // yol: ilk tekrarlanmamış adres; bizim çağrı zaten tekrarlandıysa hayır
  int entry = -1, count = 0;
  size_t x = 7;
  while (!(f[x + 6] & 1)) {
    x += 7;
    if (x + 7 > n) return say(why, "adres alanı bozuk"), -1;
    count++;
    if (sameCall(f + x, my) && (f[x + 6] & 0x80)) return say(why, "zaten tekrarlandı"), -1;
    if (entry < 0 && !(f[x + 6] & 0x80)) entry = (int)x;
  }
  if (x + 7 + 2 > n) return say(why, "adres alanı bozuk"), -1;
  if (entry < 0) return say(why, "yol tükenmiş"), -1;

  const uint8_t* e = f + entry;
  int action;                                       // 0 bize, 1 WIDE1-1, 2 WIDE2-N
  if (sameCall(e, my)) {
    action = 0;
  } else {
    if (e[0] != ('W' << 1) || e[1] != ('I' << 1) || e[2] != ('D' << 1) || e[3] != ('E' << 1) || e[5] != (' ' << 1))
      return say(why, "yol WIDEn-N değil"), -1;
    int nn = (e[6] >> 1) & 15;
    if (e[4] == ('1' << 1)) {
      if (nn != 1) return say(why, "WIDE1-N, N 1 değil"), -1;
      action = 1;
    } else if (e[4] == ('2' << 1)) {
      if (nn < 1 || nn > 2) return say(why, "WIDE2-N, N 1..2 değil"), -1;
      if (count >= 8) return say(why, "yol dolu"), -1;
      action = 2;
    } else {
      return say(why, "WIDE1 / WIDE2 değil"), -1;
    }
  }

  size_t outN = n + (action == 2 ? 7 : 0);
  if (outN > cap || outN > MAX_OUT) return say(why, "çerçeve uzun"), -1;
  memcpy(out, f, entry);
  size_t o = entry;
  if (action == 0) {
    memcpy(out + o, e, 7);
    out[o + 6] |= 0x80;
    o += 7;
  } else {
    // çağrımız*: eski girdinin son adres biti korunur (WIDE2-N'de araya girer, son değildir)
    memcpy(out + o, my, 6);
    uint8_t last = action == 1 ? (e[6] & 1) : 0;
    out[o + 6] = (uint8_t)((my[6] & 0x7E) | last | 0x80);
    o += 7;
    if (action == 2) {                              // WIDE2: N - 1, 0 ise H
      memcpy(out + o, e, 6);
      int nn = ((e[6] >> 1) & 15) - 1;
      uint8_t b = (uint8_t)(0x60 | (nn << 1) | (e[6] & 1));
      if (nn == 0) b |= 0x80;
      out[o + 6] = b;
      o += 7;
    }
  }
  memcpy(out + o, f + entry + 7, n - entry - 7);
  o += n - entry - 7;
  if (why) *why = nullptr;
  return (int)o;
}

}  // namespace Ax25Digi
