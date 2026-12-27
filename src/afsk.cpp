#include "afsk.h"
#include <string.h>

namespace Afsk {
namespace {

// 256 noktalı sinüs tablosu, genlik 127
const int8_t SIN[256] = {
    0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
    49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
    90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
    117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
    127, 127, 127, 127, 126, 126, 126, 125, 125, 124, 123, 122, 122, 121, 120, 118,
    117, 116, 115, 113, 112, 111, 109, 107, 106, 104, 102, 100, 98, 96, 94, 92,
    90, 88, 85, 83, 81, 78, 76, 73, 71, 68, 65, 63, 60, 57, 54, 51,
    49, 46, 43, 40, 37, 34, 31, 28, 25, 22, 19, 16, 12, 9, 6, 3,
    0, -3, -6, -9, -12, -16, -19, -22, -25, -28, -31, -34, -37, -40, -43, -46,
    -49, -51, -54, -57, -60, -63, -65, -68, -71, -73, -76, -78, -81, -83, -85, -88,
    -90, -92, -94, -96, -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100, -98, -96, -94, -92,
    -90, -88, -85, -83, -81, -78, -76, -73, -71, -68, -65, -63, -60, -57, -54, -51,
    -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12, -9, -6, -3,
};

inline int8_t sinAt(uint32_t ph) { return SIN[ph >> 24]; }
inline int8_t cosAt(uint32_t ph) { return SIN[(uint8_t)((ph >> 24) + 64)]; }

// karar vericilerin 2200 Hz kazancı (/16): 1, 1/1.4, 1.4, 1/2, 2, 1/2.8, 2.8 (-9..+9 dB, 3 dB adım).
// Sıra önemli: aynı çerçeveyi birden çok karar verici bulursa ilk bulan sayılır.
const int32_t G2[SLICERS] = {16, 11, 23, 8, 32, 6, 45};
const int LP_SH = 2;

inline int32_t mag(int32_t i, int32_t q) {
  if (i < 0) i = -i;
  if (q < 0) q = -q;
  int32_t mx = i > q ? i : q, mn = i > q ? q : i;
  return mx + (mn >> 2) + (mn >> 3);
}

const size_t MIN_FRAME = 18;
const uint8_t FIX_PRE = 4;          // 14 adres + denetim + PID + 2 FCS

// ön süzgeç: 900..2500 Hz bant geçiren FIR, 19200 örnek/s için (Q12; 1200 / 2200 Hz'de -2 dB,
// 600 Hz'de -11, 3000 Hz'de -16, 4000 Hz'de -64 dB). Bant dışı gürültü ilişkilendiriciye girmesin.
const int16_t BP[PRE_TAPS] = {5,   -1,   -4,   0,   15,  33,  25,  -38, -165, -311, -388,
                              -312, -59, 296, 607, 730, 607, 296, -59, -312, -388, -311,
                              -165, -38, 25,  33,  15,  0,   -4,  -1,  5};

}  // namespace

uint16_t crc16(const uint8_t* d, size_t n) {
  uint16_t c = 0xFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0x8408 : c >> 1;
  }
  return c ^ 0xFFFF;
}

void Demod::begin(uint32_t rate, FrameCb cb, void* ctx) {
  cb_ = cb;
  ctx_ = ctx;
  rate_ = rate;
  n_ = (int)((rate + 600) / 1200);
  if (n_ > 32) n_ = 32;
  if (n_ < 4) n_ = 4;
  pllStep_ = (int32_t)(((uint64_t)1 << 32) * 1200 / rate);
  inc1_ = (uint32_t)(((uint64_t)1 << 32) * 1200 / rate);
  inc2_ = (uint32_t)(((uint64_t)1 << 32) * 2200 / rate);
  memset(ring_, 0, sizeof ring_);
  memset(sum_, 0, sizeof sum_);
  ri_ = 0;
  for (int s = 0; s < SLICERS; s++) sl_[s] = Slicer();
}

bool Demod::dcd() const {
  for (int s = 0; s < SLICERS; s++)
    if (sl_[s].tData && t_ - sl_[s].tData < rate_ / 10) return true;
  return false;
}

void Demod::process(const uint16_t* in, size_t n) {
  for (size_t i = 0; i < n; i++) {
    // DC: ~25 ms zaman sabitli ortalama (Q8)
    int32_t q = (int32_t)in[i] << 8;
    dc_ += (q - dc_) >> 9;
    int32_t x0 = (q - dc_) >> 8;                    // yaklaşık -2048..2047
    pre_[pi_] = (int16_t)x0;
    int32_t acc = 0;
    for (int k = 0, j = pi_; k < PRE_TAPS; k++) {
      acc += BP[k] * pre_[j];
      if (--j < 0) j = PRE_TAPS - 1;
    }
    if (++pi_ >= PRE_TAPS) pi_ = 0;
    int32_t x = rate_ == 19200 ? acc >> 12 : x0;    // süzgeç katsayıları yalnız 19200 için

    lvlAcc_ += x < 0 ? -x : x;
    if (++lvlN_ >= rate_ / 4) {
      level = lvlAcc_ / lvlN_;
      lvlAcc_ = lvlN_ = 0;
    }

    // bir bit uzunluğunda kayan pencereli dördün ilişkilendirici (1200 ve 2200 Hz)
    int32_t p[4] = {x * cosAt(ph1_), x * sinAt(ph1_), x * cosAt(ph2_), x * sinAt(ph2_)};
    ph1_ += inc1_;
    ph2_ += inc2_;
    for (int k = 0; k < 4; k++) {
      sum_[k] += p[k] - ring_[k][ri_];
      ring_[k][ri_] = p[k];
    }
    if (++ri_ >= n_) ri_ = 0;
    t_++;

    // genlikler (yaklaşık: büyük + 3/8 küçük, hata < %7)
    int32_t m = mag(sum_[0], sum_[1]) >> 4;
    int32_t s = mag(sum_[2], sum_[3]) >> 4;

    for (int k = 0; k < nSlicers; k++) {
      Slicer& z = sl_[k];
      int32_t d = m - ((s * G2[k]) >> 4);           // 2200 Hz kazancı G2 / 16
      z.lp += (d - z.lp) >> LP_SH;                  // alçak geçiren (ton kararındaki titremeyi azaltır)
      bool tone = z.lp > 0;
      // DPLL: ton değişiminde faz sıfıra doğru çekilir; taşmada (pozitiften negatife) bit örneklenir
      int32_t prev = z.pll;
      z.pll = (int32_t)((uint32_t)z.pll + (uint32_t)pllStep_);
      if (prev > 0 && z.pll < 0) onBit(k, z, tone, z.lp < 0 ? -z.lp : z.lp);
      if (tone != z.last) {
        bool locked = z.tData && t_ - z.tData < rate_ / 20;
        z.pll = locked ? (int32_t)(((int64_t)z.pll * 3) >> 2) : z.pll >> 1;
        z.last = tone;
      }
    }
  }
}

void Demod::onBit(int s, Slicer& z, bool tone, int32_t conf) {
  // NRZI: ton değişmediyse 1, değiştiyse 0
  uint8_t b = tone == z.prevBit ? 1 : 0;
  z.prevBit = tone;
  z.pat = (uint8_t)((z.pat >> 1) | (b << 7));
  if (z.sinceFlag < 255) z.sinceFlag++;

  if (z.pat == 0x7E) {                              // bayrak
    if (s == 0) flags++;
    // gürültü de ara sıra bayrak deseni üretir: taşıyıcı sayılması için art arda 3 bayrak
    z.run = z.sinceFlag == 8 ? (z.run < 255 ? z.run + 1 : 255) : 1;
    z.sinceFlag = 0;
    if (z.run >= 3) z.tData = t_;
    if (z.inFrame && z.nb == 7 && z.len >= MIN_FRAME) frameEnd(s, z);
    z.pre = z.run;
    z.nWeak = 0;
    z.inFrame = true;
    z.len = 0;
    z.nb = 0;
    z.acc = 0;
    return;
  }
  if ((z.pat & 0xFE) == 0xFE) {                     // 7 bir: iptal / taşıyıcı yok
    z.inFrame = false;
    z.run = 0;
    return;
  }
  if ((z.pat & 0xFC) == 0x7C) return;               // beş birden sonra doldurma sıfırı
  if (!z.inFrame) return;
  {
    // bu tonun kararı ne kadar zayıfsa düzeltmede o kadar öncelikli aday
    uint16_t pos = (uint16_t)(z.len * 8 + z.nb);
    if (z.nWeak < FIX_CAND) {
      z.weakPos[z.nWeak] = pos;
      z.weakConf[z.nWeak++] = conf;
    } else {
      int mx = 0;
      for (int i = 1; i < FIX_CAND; i++)
        if (z.weakConf[i] > z.weakConf[mx]) mx = i;
      if (conf < z.weakConf[mx]) {
        z.weakPos[mx] = pos;
        z.weakConf[mx] = conf;
      }
    }
  }
  z.acc = (uint8_t)((z.acc >> 1) | (b << 7));
  if (++z.nb == 8) {
    if (z.len >= MAX_FRAME) {
      z.inFrame = false;
      return;
    }
    z.buf[z.len++] = z.acc;
    z.nb = 0;
    if (z.run >= 3) z.tData = t_;                   // ön ekli çerçevenin verisi
  }
}

void Demod::frameEnd(int s, Slicer& z) {
  size_t n = z.len;
  uint16_t c = crc16(z.buf, n - 2);
  bool fix = false;
  if (c != (uint16_t)(z.buf[n - 2] | (z.buf[n - 1] << 8))) {
    // düzeltme yalnız gerçek ön ekli (art arda en az FIX_PRE bayrak) çerçevede: gürültüden
    // rastgele çıkan "çerçeve"lerde yanlış düzeltme olmasın
    if (!fixBits || z.pre < FIX_PRE || !tryFix(z)) {
      if (s == 0) badFcs++;
      return;
    }
    c = crc16(z.buf, n - 2);
    fix = true;
  }
  if (deliver(s, z.buf, n, c, fix) && fix) fixed++;
}

bool Demod::deliver(int s, const uint8_t* b, size_t n, uint16_t c, bool fix) {
  // aynı çerçeveyi başka karar verici de bulduysa (1 s içinde, aynı FCS ve uzunluk) bir kez ver
  if (frames && c == lastCrc_ && n == lastLen_ && t_ - lastT_ < rate_) return false;
  lastCrc_ = c;
  lastLen_ = (uint16_t)n;
  lastT_ = t_;
  frames++;
  perSlicer[s]++;
  lastFixed = fix;
  if (cb_) cb_(b, n - 2, s, ctx_);
  lastFixed = false;
  return true;
}

namespace {
// CRC kaydının bir bitlik ilerlemesi (girdi 0)
inline uint16_t step(uint16_t d) { return (d & 1) ? (d >> 1) ^ 0x8408 : d >> 1; }
// Düzeltilmiş çerçeve için sıkı sağlamlık denetimi (çok bitli bozulmada CRC yanlışlıkla
// "tutabilir"): UI / F0, adreslerde yalnız büyük harf / rakam, gönderende harf ve rakam,
// bilgi alanı yazdırılabilir ASCII (Mic-E için 0x1C..0x1F da).
bool plausible(const uint8_t* f, size_t n) {
  size_t na = 0;
  while (true) {
    if ((na + 1) * 7 > n) return false;
    const uint8_t* a = f + na * 7;
    bool space = false, dig = false, let = false;
    for (int i = 0; i < 6; i++) {
      if (a[i] & 1) return false;
      char c = (char)(a[i] >> 1);
      if (c == ' ') { space = true; continue; }
      if (space) return false;                      // boşluktan sonra harf olmaz
      if (c >= '0' && c <= '9') dig = true;
      else if (c >= 'A' && c <= 'Z') let = true;
      else return false;
    }
    if (!dig && !let) return false;
    if (na == 1 && !(dig && let)) return false;     // gönderen: çağrı işareti
    if (a[6] & 1) break;
    if (++na >= 10) return false;
  }
  if (na < 1) return false;
  size_t p = (na + 1) * 7;
  if (p + 3 > n || f[p] != 0x03 || f[p + 1] != 0xF0) return false;
  for (p += 2; p < n; p++)
    if (f[p] < 0x1C || f[p] > 0x7E) return false;
  return true;
}

// FCS dahil bütün çerçeve üstünden ters çevrilmemiş CRC kaydı; doğru çerçevede 0xF0B8 olur
uint16_t reg(const uint8_t* d, size_t n) {
  uint16_t c = 0xFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (int k = 0; k < 8; k++) c = step(c);
  }
  return c;
}
}  // namespace

// CRC doğrusal: bir biti çevirmek kayıtta yalnız o bitten sonra kalan bit sayısına bağlı sabit
// bir fark bırakır. NRZI'de yanlış okunan tek bir ton, çözülen veride yan yana iki biti (i, i+1)
// bozar. Yalnız kararı en zayıf FIX_CAND tonun konumları aday alınır (bütün konumlar denenseydi
// çok bitli bozulmada CRC yanlış bir yerde "tutabilirdi"); bir aday ya da iki adayın birlikte
// farkı CRC kalıntısını tutuyorsa bitler çevrilir. Sonuç ancak geçerli görünen bir APRS
// çerçevesiyse kabul edilir.
bool Demod::tryFix(Slicer& z) {
  uint8_t* b = z.buf;
  const size_t n = z.len;
  const uint16_t r = reg(b, n) ^ 0xF0B8;
  if (!r) return false;
  const int bits = (int)n * 8;
  int nc = 0;
  uint16_t pos[FIX_CAND];
  uint16_t dd[FIX_CAND];            // adayın (i, i+1) çiftinin CRC farkı
  for (int i = 0; i < z.nWeak; i++)
    if (z.weakPos[i] + 1 < bits) pos[nc++] = z.weakPos[i];
  if (!nc) return false;
  for (int i = 0; i < nc; i++) dd[i] = 0;
  // sondan başa bir geçişte her konumun farkı: d = step^(bits-1-p)(0x8408)
  uint16_t d = 0x8408;
  for (int p = bits - 1; p >= 0; p--) {
    for (int i = 0; i < nc; i++)
      if (pos[i] == p || pos[i] + 1 == p) dd[i] ^= d;
    d = step(d);
  }
  auto flip = [&](int p) {
    b[p >> 3] ^= (uint8_t)(1 << (p & 7));
    b[(p + 1) >> 3] ^= (uint8_t)(1 << ((p + 1) & 7));
  };
  for (int i = 0; i < nc; i++) {
    if (dd[i] != r) continue;
    flip(pos[i]);
    if (plausible(b, n - 2)) return true;
    flip(pos[i]);
  }
  if (!fixTwo) return false;
  for (int i = 0; i < nc; i++)
    for (int j = i + 1; j < nc; j++) {
      if ((uint16_t)(dd[i] ^ dd[j]) != r) continue;
      flip(pos[i]);
      flip(pos[j]);
      if (plausible(b, n - 2)) return true;
      flip(pos[j]);
      flip(pos[i]);
    }
  return false;
}

// ---------------------------------------------------------------------------------------------

namespace {
// AX.25 adresi -> "ÇAĞRI-SSID"; geçersiz karakterde false
bool addr(const uint8_t* a, char* o, size_t cap, size_t& w) {
  for (int i = 0; i < 6; i++) {
    uint8_t c = a[i];
    if (c & 1) return false;                        // adres sonu biti yalnız SSID baytında olur
    c >>= 1;
    if (c == ' ') continue;
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) return false;
    if (w + 1 >= cap) return false;
    o[w++] = (char)c;
  }
  if (w == 0) return false;
  uint8_t ssid = (a[6] >> 1) & 15;
  if (ssid) {
    if (w + 3 >= cap) return false;
    o[w++] = '-';
    if (ssid >= 10) o[w++] = '1';
    o[w++] = (char)('0' + ssid % 10);
  }
  return true;
}
}  // namespace

int toTnc2(const uint8_t* f, size_t n, char* out, size_t cap) {
  if (n < 16 || cap < 32) return -1;
  // adres alanı: hedef, gönderen, en çok 8 yol; son adresin bit 0'ı 1
  size_t na = 0;
  while (true) {
    if ((na + 1) * 7 > n) return -1;
    if (f[na * 7 + 6] & 1) break;
    if (++na >= 10) return -1;
  }
  na++;
  if (na < 2) return -1;
  size_t p = na * 7;
  if (p + 2 > n || f[p] != 0x03 || f[p + 1] != 0xF0) return -1;   // APRS: UI çerçevesi, PID F0
  p += 2;

  size_t w = 0;
  size_t start = w;
  if (!addr(f + 7, out, cap, w)) return -1;          // gönderen
  (void)start;
  if (w + 1 >= cap) return -1;
  out[w++] = '>';
  size_t w0 = w;
  if (!addr(f, out, cap, w) || w == w0) return -1;   // hedef
  // yıldız: H biti kurulu son yol adresi
  int lastH = -1;
  for (size_t i = 2; i < na; i++)
    if (f[i * 7 + 6] & 0x80) lastH = (int)i;
  for (size_t i = 2; i < na; i++) {
    if (w + 1 >= cap) return -1;
    out[w++] = ',';
    if (!addr(f + i * 7, out, cap, w)) return -1;
    if ((int)i == lastH) {
      if (w + 1 >= cap) return -1;
      out[w++] = '*';
    }
  }
  if (w + 1 >= cap) return -1;
  out[w++] = ':';
  for (; p < n; p++) {
    uint8_t c = f[p];
    if (c == 0) return -1;                          // APRS-IS'te NUL olmaz
    if (c == '\r' || c == '\n') c = ' ';
    if (w + 1 >= cap) return -1;
    out[w++] = (char)c;
  }
  out[w] = 0;
  return (int)w;
}

}  // namespace Afsk
