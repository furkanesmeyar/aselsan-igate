#include "audio.h"
#include "afsk.h"
#include "pins.h"

#if CONFIG_IDF_TARGET_ESP32C3 && PIN_AUDIO >= 0
#include <driver/adc.h>
#include <freertos/queue.h>
#include <freertos/stream_buffer.h>

namespace Audio {
namespace {

struct Frame {
  uint16_t n;
  bool fixed;
  uint8_t d[Afsk::MAX_FRAME];
};

TaskHandle_t task = nullptr;
bool adcOk = false;
String adcErr;
volatile bool decOn = true;
volatile bool tapOn = false;
StreamBufferHandle_t tap = nullptr;   // görev -> web (seviye / WAV)
QueueHandle_t frameQ = nullptr;       // görev -> ana döngü (çözülen çerçeveler)
Afsk::Demod demod;
uint8_t dma[1024];
uint16_t smp[256];
Frame fTask;                          // yalnız görevde (onFrame)
Frame fLoop;                          // yalnız ana döngüde (poll)
volatile uint32_t nDropped = 0, nNotAprs = 0, tLast = 0;
volatile uint32_t rateNow = 0;        // ölçülen örnek / s (son ~1 s)
uint32_t winN = 0, winT = 0;

void onFrame(const uint8_t* d, size_t n, int, void*) {
  fTask.n = (uint16_t)n;
  fTask.fixed = demod.lastFixed;
  memcpy(fTask.d, d, n);
  if (xQueueSend(frameQ, &fTask, 0) != pdTRUE) nDropped++;
}

bool adcStart(String& err) {
  adc_digi_init_config_t ic = {};
  ic.max_store_buf_size = 4096;
  ic.conv_num_each_intr = 256;
  ic.adc1_chan_mask = BIT(PIN_AUDIO);
  ic.adc2_chan_mask = 0;
  if (adc_digi_initialize(&ic) != ESP_OK) {
    err = "ADC başlatılamadı";
    return false;
  }
  adc_digi_pattern_config_t pat = {};
  pat.atten = ADC_ATTEN_DB_11;
  pat.channel = PIN_AUDIO;
  pat.unit = 0;
  pat.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;
  adc_digi_configuration_t dc = {};
  dc.conv_limit_en = false;
  dc.conv_limit_num = 250;
  dc.pattern_num = 1;
  dc.adc_pattern = &pat;
  dc.sample_freq_hz = RATE;
  dc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
  dc.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
  if (adc_digi_controller_configure(&dc) != ESP_OK || adc_digi_start() != ESP_OK) {
    adc_digi_deinitialize();
    err = "ADC ayarlanamadı";
    return false;
  }
  return true;
}

void taskFn(void*) {
  for (;;) {
    uint32_t len = 0;
    esp_err_t e = adc_digi_read_bytes(dma, sizeof dma, &len, 100);
    // ESP_ERR_INVALID_STATE: halka tampon bir kez taştı (IDF 4.4'te bayrak kalıcı; veri yine gelir)
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) continue;   // zaman aşımı
    size_t k = 0;
    for (uint32_t i = 0; i + 4 <= len && k < 256; i += 4) {
      adc_digi_output_data_t* d = (adc_digi_output_data_t*)&dma[i];
      if (d->type2.unit == 0 && d->type2.channel == PIN_AUDIO) smp[k++] = d->type2.data;
    }
    if (!k) continue;
    winN += k;
    uint32_t now = millis();
    if (now - winT >= 1000) {
      rateNow = winT ? winN * 1000 / (now - winT) : 0;
      winN = 0;
      winT = now;
    }
    if (decOn) demod.process(smp, k);
    if (tapOn) xStreamBufferSend(tap, smp, k * 2, 0);   // yer yoksa atılır (web yavaş)
  }
}

}  // namespace

bool supported() { return true; }

void begin() {
  if (PIN_SQL >= 0) pinMode(PIN_SQL, INPUT_PULLUP);
  if (task) return;
  frameQ = xQueueCreate(6, sizeof(Frame));
  tap = xStreamBufferCreate(16384, 2);
  demod.begin(RATE, onFrame, nullptr);
  adcOk = frameQ && tap && adcStart(adcErr);
  if (!adcOk) {
    if (!adcErr.length()) adcErr = "Bellek yetmedi";
    return;
  }
  // ana döngüden (öncelik 1) yüksek: WAV gönderirken ya da ağ beklerken örnek kaçmasın
  xTaskCreate(taskFn, "ses", 4096, nullptr, 3, &task);
}

int sqlRaw() { return PIN_SQL >= 0 ? digitalRead(PIN_SQL) : -1; }
bool sqlOpen() { return PIN_SQL >= 0 && digitalRead(PIN_SQL) == LOW; }
bool running() { return tapOn; }

bool start(String& err) {
  if (!adcOk) {
    err = adcErr;
    return false;
  }
  tapOn = false;
  delay(30);                                        // görev son parçayı bıraksın
  xStreamBufferReset(tap);
  tapOn = true;
  return true;
}

void stop() { tapOn = false; }

size_t read(uint16_t* out, size_t n, uint32_t timeoutMs) {
  if (!tapOn) return 0;
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < n) {
    uint32_t left = timeoutMs - min(timeoutMs, millis() - t0);
    size_t b = xStreamBufferReceive(tap, out + got, (n - got) * 2, pdMS_TO_TICKS(left));
    got += b / 2;
    if (!b || millis() - t0 >= timeoutMs) break;
  }
  return got;
}

void setDecoder(bool on) { decOn = on; }
void setFixBits(bool on) { demod.fixBits = on; }
bool decoderOn() { return adcOk && decOn; }

bool poll(String& line, uint8_t* frame, size_t& n, bool* fixed) {
  if (!frameQ) return false;
  static char buf[600];
  while (xQueueReceive(frameQ, &fLoop, 0) == pdTRUE) {
    if (Afsk::toTnc2(fLoop.d, fLoop.n, buf, sizeof buf) < 0) {
      nNotAprs++;
      continue;
    }
    tLast = millis();
    line = buf;
    memcpy(frame, fLoop.d, fLoop.n);
    n = fLoop.n;
    if (fixed) *fixed = fLoop.fixed;
    return true;
  }
  return false;
}

DecStats stats() {
  DecStats s = {};
  s.frames = demod.frames;
  s.flags = demod.flags;
  s.badFcs = demod.badFcs;
  s.fixed = demod.fixed;
  s.notAprs = nNotAprs;
  s.dropped = nDropped;
  s.rate = rateNow;
  for (int i = 0; i < Afsk::SLICERS && i < 7; i++) s.perSlicer[i] = demod.perSlicer[i];
  s.level = demod.level;
  s.dcd = demod.dcd();
  s.lastMs = tLast;
  return s;
}

}  // namespace Audio

#else

namespace Audio {
bool supported() { return false; }
void begin() {}
int sqlRaw() { return -1; }
bool sqlOpen() { return false; }
bool running() { return false; }
bool start(String& err) {
  err = "Ses girişi şimdilik yalnız ESP32-C3'te";
  return false;
}
void stop() {}
size_t read(uint16_t*, size_t, uint32_t) { return 0; }
void setDecoder(bool) {}
void setFixBits(bool) {}
bool decoderOn() { return false; }
bool poll(String&, uint8_t*, size_t&, bool*) { return false; }
DecStats stats() { return DecStats{}; }
}  // namespace Audio

#endif
