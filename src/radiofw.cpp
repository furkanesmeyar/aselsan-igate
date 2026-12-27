#include "radiofw.h"
#include <esp_partition.h>
#include <mbedtls/sha256.h>
#include "radio.h"
#include "store.h"

namespace RadioFw {
namespace {

const esp_partition_t* part = nullptr;
Check chk;

// Telsizin seri yükleyicisi (0x010100..0x0105C7, 1224 bayt; 0D 03 ile RAM'e kopyalanıp çalışır).
// Dosyadaki blok bununla aynı olmazsa telsiz bir daha seri porttan güncellenemez. ASELSAN'ın kodu
// repoya konmaz: yalnız SHA-256 özeti (orijinal YA4000S ve yATOLYE yapılarında aynı).
const uint32_t LOADER_LO = 0x010100, LOADER_HI = 0x0105C8;
const uint8_t LOADER_SHA[32] = {0x48, 0xea, 0xfc, 0x3c, 0xd5, 0x50, 0x9b, 0xfd, 0xb3, 0xec, 0xed,
                                0x77, 0xfe, 0x60, 0xae, 0x3d, 0x98, 0xf5, 0xb6, 0xa2, 0x78, 0xdc,
                                0x31, 0x50, 0x92, 0xcf, 0x1c, 0x05, 0x10, 0x9b, 0x31, 0x16};

// yükleme durumu
enum Fmt : uint8_t { F_NONE, F_BIN, F_SREC };
Fmt fmt = F_NONE;
bool upOn = false, upErr = false;
uint32_t binOff = 0, nBytes = 0;
String line;          // S-record: yarım satır
String upName;

// telsize yazarken blok haritası ve sağlama düzeltmesi
uint8_t used[(Radio::FW_HI - Radio::FW_LO) / Radio::FW_BLOCK / 8];
bool fixSum = false;
uint8_t sumHi = 0, sumLo = 0;
uint8_t lastPhase = Radio::FW_IDLE;

bool partWrite(uint32_t addr, const uint8_t* d, size_t n) {
  if (addr >= 0x20000 || n > 0x20000 - addr) return false;
  return esp_partition_write(part, addr, d, n) == ESP_OK;
}

bool partRead(uint32_t addr, uint8_t* d, size_t n) {
  if (!part || addr >= 0x20000 || n > 0x20000 - addr) return false;
  return esp_partition_read(part, addr, d, n) == ESP_OK;
}

// Radio::fwWrite okuyucusu: ROM sağlama toplamı düzeltmesini uygular
bool reader(uint32_t addr, uint8_t* d, size_t n) {
  if (!partRead(addr, d, n)) return false;
  if (fixSum)
    for (size_t i = 0; i < n; i++) {
      if (addr + i == 0x10003) d[i] = sumHi;
      if (addr + i == 0x10004) d[i] = sumLo;
    }
  return true;
}

int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// Bir S-record satırı
bool srecLine(const String& l, String& err) {
  if (l.length() == 0) return true;
  if (l[0] != 'S' || l.length() < 4) {
    err = "S-record satırı değil";
    return false;
  }
  char t = l[1];
  int al = t == '1' ? 2 : t == '2' ? 3 : t == '3' ? 4 : 0;
  if ((l.length() - 2) % 2) {
    err = "S-record satırı bozuk";
    return false;
  }
  uint8_t b[300];
  size_t n = (l.length() - 2) / 2;
  if (n > sizeof b || n < 3) {
    err = "S-record satırı çok uzun / kısa";
    return false;
  }
  uint8_t sum = 0;
  for (size_t i = 0; i < n; i++) {
    int h = hexv(l[2 + 2 * i]), lo = hexv(l[3 + 2 * i]);
    if (h < 0 || lo < 0) {
      err = "S-record satırında onaltılık olmayan karakter";
      return false;
    }
    b[i] = h << 4 | lo;
    sum += b[i];
  }
  if (sum != 0xFF || b[0] != n - 1) {
    err = "S-record sağlaması tutmuyor";
    return false;
  }
  if (!al) return true;                      // S0 başlık, S5 sayı, S7..S9 son
  if ((size_t)al + 2 > n) {
    err = "S-record satırı kısa";
    return false;
  }
  uint32_t a = 0;
  for (int i = 0; i < al; i++) a = a << 8 | b[1 + i];
  const uint8_t* d = b + 1 + al;
  size_t dn = n - 2 - al;
  if (a >= 0x20000 || dn > 0x20000 - a) {
    err = "S-record adresi telsiz flash'ının dışında (0x" + String(a, HEX) + ")";
    return false;
  }
  if (!partWrite(a, d, dn)) {
    err = "ESP flash'ına yazılamadı";
    return false;
  }
  nBytes += dn;
  return true;
}

String hdrText(const uint8_t* h, size_t n) {
  String s, best;
  for (size_t i = 9; i < n; i++) {
    uint8_t c = h[i];
    if (c >= 32 && c < 127) s += (char)c;
    else {
      s.trim();
      if (s.length() > best.length()) best = s;
      s = "";
    }
  }
  s.trim();
  if (s.length() > best.length()) best = s;
  return best;
}

void analyse() {
  Check c;
  c.name = chk.name;
  c.bytes = chk.bytes;
  uint8_t buf[256];
  if (!part) {
    c.error = "ESP'de dosya bölümü yok";
    chk = c;
    return;
  }
  // boş mu
  bool any = false;
  for (uint32_t a = Radio::FW_LO; a < Radio::FW_HI && !any; a += sizeof buf) {
    partRead(a, buf, sizeof buf);
    for (size_t i = 0; i < sizeof buf; i++)
      if (buf[i] != 0xFF) {
        any = true;
        break;
      }
  }
  c.present = any;
  if (!any) {
    c.error = "Dosyada telsiz yazılımı yok (0x2000..0x1FFFF boş)";
    chk = c;
    return;
  }
  // blok haritası, ROM toplamı (0x2000..0xFFFF)
  memset(used, 0, sizeof used);
  uint16_t sum = 0;
  for (uint32_t a = Radio::FW_LO; a < Radio::FW_HI; a += Radio::FW_BLOCK) {
    partRead(a, buf, Radio::FW_BLOCK);
    bool u = false;
    for (uint32_t i = 0; i < Radio::FW_BLOCK; i++) {
      if (buf[i] != 0xFF) u = true;
      if (a < 0x10000) sum += buf[i];
    }
    if (u) {
      uint32_t k = (a - Radio::FW_LO) / Radio::FW_BLOCK;
      used[k >> 3] |= 1 << (k & 7);
      c.blocks++;
    }
  }
  uint8_t v[2];
  partRead(0xFFFE, v, 2);
  uint16_t rv = v[0] | v[1] << 8;
  if (rv < 0x2000 || rv == 0xFFFF) {
    c.error = "Reset vektörü (0xFFFE) yok ya da geçersiz: bu bir ASELSAN 4000 yazılımı değil";
    chk = c;
    return;
  }
  // yükleyici
  mbedtls_sha256_context sh;
  mbedtls_sha256_init(&sh);
  mbedtls_sha256_starts(&sh, 0);
  for (uint32_t a = LOADER_LO; a < LOADER_HI;) {
    size_t n = min((uint32_t)sizeof buf, LOADER_HI - a);
    partRead(a, buf, n);
    mbedtls_sha256_update(&sh, buf, n);
    a += n;
  }
  uint8_t dig[32];
  mbedtls_sha256_finish(&sh, dig);
  mbedtls_sha256_free(&sh);
  if (memcmp(dig, LOADER_SHA, 32)) {
    c.error = "Seri yükleyici (0x010100..0x0105C7) bilinen yükleyiciyle aynı değil ya da eksik. Bu dosya "
              "yüklenirse telsiz bir daha seri porttan güncellenemez.";
    chk = c;
    return;
  }
  // başlık
  uint8_t h[128];
  partRead(0x10000, h, sizeof h);
  bool hdr = false;
  for (int i = 0; i < 16; i++) hdr |= h[i] != 0xFF;
  if (!hdr) {
    c.error = "Sürüm başlığı (0x010000) yok";
    chk = c;
    return;
  }
  char t[40];
  if (h[2] < 100)
    snprintf(t, sizeof t, "%c%c %c%u-%u", h[9], h[10], h[0], h[1], h[2]);
  else
    snprintf(t, sizeof t, "%c%c %c%u-?", h[9], h[10], h[0], h[1]);
  c.version = t;
  snprintf(t, sizeof t, "%02u.%02u.%u", h[5], h[6], (unsigned)(h[7] | h[8] << 8));
  c.date = t;
  c.text = hdrText(h, sizeof h);
  c.romSum = sum;
  c.storedSum = h[3] << 8 | h[4];
  c.sumFixed = c.romSum != c.storedSum;
  c.ok = true;
  chk = c;
}

void task(void*) {
  Radio::fwWrite(reader, used);
  vTaskDelete(nullptr);
}

}  // namespace

void begin() {
  part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (part && part->size < 0x20000) part = nullptr;
  analyse();
}

bool uploadStart(const String& name, String& err) {
  if (Radio::fwActive()) {
    err = "Telsiz yazılımı yükleniyor";
    return false;
  }
  if (!part) {
    err = "ESP'de dosya bölümü yok";
    return false;
  }
  if (esp_partition_erase_range(part, 0, 0x20000) != ESP_OK) {
    err = "ESP flash'ı silinemedi";
    return false;
  }
  upOn = true;
  upErr = false;
  fmt = F_NONE;
  binOff = nBytes = 0;
  line = "";
  upName = name;
  chk = Check();
  return true;
}

bool uploadChunk(const uint8_t* d, size_t n, String& err) {
  if (!upOn || upErr) return false;
  if (fmt == F_NONE && n) fmt = d[0] == 'S' ? F_SREC : F_BIN;
  if (fmt == F_BIN) {
    if (binOff + n > 0x20000) {
      err = "Dosya 128 KB'tan büyük: telsiz flash'ına sığmaz";
      upErr = true;
      return false;
    }
    // 0x0000..0x1FFF (RAM / SFR) yazılmaz
    for (size_t i = 0; i < n;) {
      uint32_t a = binOff + i;
      size_t k = n - i;
      if (a < Radio::FW_LO) {
        size_t skip = min(k, (size_t)(Radio::FW_LO - a));
        i += skip;
        continue;
      }
      if (!partWrite(a, d + i, k)) {
        err = "ESP flash'ına yazılamadı";
        upErr = true;
        return false;
      }
      nBytes += k;
      i += k;
    }
    binOff += n;
    return true;
  }
  for (size_t i = 0; i < n; i++) {
    char c = (char)d[i];
    if (c == '\r' || c == '\n') {
      if (!srecLine(line, err)) {
        upErr = true;
        return false;
      }
      line = "";
    } else if (line.length() < 600) {
      line += c;
    } else {
      err = "S-record satırı çok uzun";
      upErr = true;
      return false;
    }
  }
  return true;
}

bool uploadFinish(String& err) {
  if (!upOn) return false;
  upOn = false;
  if (!upErr && fmt == F_SREC && line.length() && !srecLine(line, err)) upErr = true;
  if (upErr) {
    if (!err.length()) err = "Dosya okunamadı";
    esp_partition_erase_range(part, 0, 0x20000);
    analyse();
    return false;
  }
  chk.name = upName;
  chk.bytes = nBytes;
  analyse();
  if (!chk.ok) {
    err = chk.error;
    return false;
  }
  return true;
}

void uploadAbort() {
  if (!upOn) return;
  upOn = false;
  esp_partition_erase_range(part, 0, 0x20000);
  chk = Check();
}

const Check& check() { return chk; }

bool startWrite(String& err) {
  if (Radio::fwActive()) {
    err = "Yükleme zaten sürüyor";
    return false;
  }
  analyse();
  if (!chk.ok) {
    err = chk.error.length() ? chk.error : "Dosya yok";
    return false;
  }
  fixSum = chk.sumFixed;
  sumHi = chk.romSum >> 8;
  sumLo = chk.romSum & 0xFF;
  if (xTaskCreate(task, "telsizfw", 8192, nullptr, 1, nullptr) != pdPASS) {
    err = "Görev başlatılamadı";
    return false;
  }
  lastPhase = Radio::FW_CONNECT;
  Store::log(K_SYS, R_WARN,
             "Telsiz yazılımı yükleniyor: " + chk.version + " " + chk.date + " (" + String(chk.blocks) + " blok)");
  return true;
}

void loop() {
  uint8_t p = Radio::fwStatus().phase;
  if (p == lastPhase) return;
  lastPhase = p;
  const Radio::FwStatus& s = Radio::fwStatus();
  if (p == Radio::FW_DONE)
    Store::log(K_SYS, R_INFO, String(s.msg) + " · " + String((s.endMs - s.startMs) / 1000) + " s");
  else if (p == Radio::FW_FAIL)
    Store::log(K_SYS, R_WARN, String("Telsiz yazılımı yüklenemedi: ") + s.msg);
}

}  // namespace RadioFw
