#pragma once
#include <stddef.h>
#include <stdint.h>

// Bell 202 AFSK (1200 baud, 1200 / 2200 Hz) çözücü + HDLC / AX.25 çerçeve alıcısı.
// Yalnız tamsayı (ESP32-C3'te kayan nokta birimi yok); Arduino'ya bağımlı değil (bilgisayarda
// WAV kaydıyla sınanır). Ton seviyesi farkına (twist) karşı yedi ayrı karar verici aynı süzgeç
// çıkışını farklı kazançla okur (-9..+9 dB); CRC'si tutan her çerçeve bir kez verilir. CRC'si
// tutmayan çerçevede en zayıf birkaç tonun kararı (bir ya da iki ton) ters çevrilerek denenir.
namespace Afsk {

const int SLICERS = 7;
const size_t MAX_FRAME = 340;         // FCS dahil
const int PRE_TAPS = 31;
#ifndef AFSK_FIX_CAND
#define AFSK_FIX_CAND 12
#endif
const int FIX_CAND = AFSK_FIX_CAND;   // bit düzeltmede denenen en zayıf ton sayısı

class Demod {
 public:
  // cb: CRC'si tutan çerçeve (FCS hariç). slicer: hangi karar verici buldu.
  typedef void (*FrameCb)(const uint8_t* d, size_t n, int slicer, void* ctx);

  void begin(uint32_t rate, FrameCb cb, void* ctx);
  // ham ADC örnekleri (12 bit, 0..4095; DC burada ayıklanır)
  void process(const uint16_t* x, size_t n);

  // durum / sayaçlar
  uint32_t frames = 0;                // verilen çerçeve
  uint32_t perSlicer[SLICERS] = {};   // ilk bulan karar verici
  uint32_t flags = 0;                 // görülen HDLC bayrağı
  uint32_t badFcs = 0;                // bayrakla biten ama CRC'si tutmayan (>= 18 bayt; düzeltilemeyen)
  uint32_t fixed = 0;                 // bit çevirerek kurtarılan çerçeve
  bool fixBits = true;                // bit düzeltme
  int fixTwo = 1;                     // 1: iki zayıf tonu birlikte de dene
  bool lastFixed = false;             // geri çağrı sırasında: bu çerçeve bit düzeltmesiyle kurtarıldı
  int nSlicers = SLICERS;             // kullanılan karar verici sayısı (sınama için)
  int32_t level = 0;                  // giriş genliği (ADC sayımı, ortalama mutlak değer)
  bool dcd() const;                   // son ~100 ms içinde ön ek (art arda bayrak) / çerçeve verisi

 private:
  struct Slicer {
    bool last = false;                // son karar (true: 1200 Hz / mark)
    int32_t lp = 0;                   // süzülmüş karar büyüklüğü
    int32_t pll = 0;
    bool prevBit = false;             // NRZI için önceki örneklenen ton
    uint8_t pat = 0;                  // son 8 bit (en yenisi bit 7)
    uint8_t acc = 0;
    uint8_t nb = 0;
    bool inFrame = false;
    uint16_t len = 0;
    uint32_t tData = 0;               // son gerçek bayrak / çerçeve verisi anı (örnek)
    uint8_t sinceFlag = 0;            // son bayraktan beri bit
    uint8_t run = 0;                  // art arda (8 bit arayla) bayrak sayısı
    uint8_t pre = 0;                  // açık çerçevenin önündeki art arda bayrak sayısı
    uint8_t nWeak = 0;                // en zayıf (karar büyüklüğü en küçük) tonların veri bit konumları
    uint16_t weakPos[FIX_CAND];
    int32_t weakConf[FIX_CAND];
    uint8_t buf[MAX_FRAME];
  };

  void onBit(int s, Slicer& z, bool tone, int32_t conf);
  void frameEnd(int s, Slicer& z);
  bool tryFix(Slicer& z);
  bool deliver(int s, const uint8_t* b, size_t n, uint16_t c, bool fix);

  FrameCb cb_ = nullptr;
  void* ctx_ = nullptr;
  uint32_t rate_ = 19200;
  int n_ = 16;                        // bit başına örnek (pencere uzunluğu)
  int32_t pllStep_ = 0;
  int32_t dc_ = 2048 << 8;
  uint32_t lvlAcc_ = 0;
  uint32_t lvlN_ = 0;
  uint32_t ph1_ = 0, ph2_ = 0, inc1_ = 0, inc2_ = 0;
  int16_t pre_[PRE_TAPS] = {};
  int pi_ = 0;
  int32_t ring_[4][32] = {};
  int32_t sum_[4] = {};
  int ri_ = 0;
  uint32_t t_ = 0;                    // örnek sayacı
  uint16_t lastCrc_ = 0;
  uint16_t lastLen_ = 0;
  uint32_t lastT_ = 0;
  Slicer sl_[SLICERS];
};

// AX.25 UI çerçevesi (FCS hariç) -> TNC2 satırı, telsizin seri çıktısıyla aynı biçim:
// GÖNDEREN>HEDEF[,YOL[*]...]:bilgi  (yıldız yalnız tekrarlanmış son yolda; bilgide CR / LF boşluk).
// Dönen: satır uzunluğu, APRS UI çerçevesi değilse / sığmazsa -1.
int toTnc2(const uint8_t* f, size_t n, char* out, size_t cap);

uint16_t crc16(const uint8_t* d, size_t n);

}  // namespace Afsk
