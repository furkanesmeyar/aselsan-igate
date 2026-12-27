#pragma once
#include <stddef.h>
#include <stdint.h>

// Telsizin digipeater kuralları (yATOLYE aprs_digi.inc) ESP'de: yazılım çözücünün çözdüğü, telsizin
// kaçırdığı paketler telsize TXR: ile (ham çerçeve) verilir. Arduino'ya bağımlı değil (bilgisayarda
// sınanır). Kurallar, yoldaki ilk tekrarlanmamış (H biti 0) adrese göre:
//   ÇAĞRIM   -> ÇAĞRIM*             WIDE1-1 -> ÇAĞRIM*
//   WIDE2-2  -> ÇAĞRIM*,WIDE2-1     WIDE2-1 -> ÇAĞRIM*,WIDE2*
// Tekrarlanmaz: kendi paketi, yolda ÇAĞRIM* zaten var, başka yol (WIDE3-3, WIDE2-3, TRACE...),
// yol dolu (8 tekrarlayıcı), çerçeve 131 bayttan uzun.
namespace Ax25Digi {

const size_t MAX_IN = 131;            // telsizdeki DG_N_EN_COK (AR_CER_N - 9)
const size_t MAX_OUT = 138;           // TXR sınırı (AR_CER_N - 2)

// "TA1XF-10" -> AX.25 adresi (karakterler << 1, SSID baytı 0x60 | ssid << 1). Geçersizse false.
bool encodeCall(const char* call, uint8_t out[7]);

// f: çerçeve (FCS hariç). Tekrarlanacaksa düzenlenmiş çerçeve out'a yazılır, uzunluğu döner;
// tekrarlanmayacaksa -1. why (isteğe bağlı): neden (günlük için, Türkçe, kısa).
int rewrite(const uint8_t* f, size_t n, const uint8_t my[7], uint8_t* out, size_t cap, const char** why = nullptr);

// Tekrar süzgecinin anahtarı (telsizdeki gibi: hedef + gönderen + bilgi alanı; yol hesaba girmez)
uint32_t dupKey(const uint8_t* f, size_t n);

}  // namespace Ax25Digi
