#include "leds.h"
#include <WiFi.h>
#include <driver/gpio.h>
#include "aprsis.h"
#include "config.h"
#include "net.h"
#include "pins.h"
#include "radio.h"

namespace Leds {
namespace {

int8_t pins[L_COUNT] = {-1, -1, -1, -1, -1};   // şu an kurulu olanlar
uint8_t inv = 0;
uint32_t pulseUntil[L_COUNT] = {0};
uint32_t testStart = 0;
bool resetWarn = false;
const uint32_t RADIO_FRESH_MS = 30UL * 60000;

void write(int i, bool on) {
  if (pins[i] < 0) return;
  bool level = (inv >> i) & 1 ? !on : on;
  digitalWrite(pins[i], level ? HIGH : LOW);
}

bool blink(uint32_t now, uint32_t period) { return (now % period) < period / 2; }

}  // namespace

const char* name(Id id) {
  static const char* const N[] = {"Güç", "İnternet", "iGate", "RX", "TX"};
  return id < L_COUNT ? N[id] : "?";
}

bool pinUsable(int pin, String& why) {
  if (!pinOk(pin, true, why)) return false;
  if (pin >= 0 && (pin == cfg.radioRx || pin == cfg.radioTx)) {
    why = "telsiz hattında";
    return false;
  }
  if (pin >= 0 && (pin == PIN_AUDIO || pin == PIN_SQL)) {
    why = "telsiz ses / susturma girişi";
    return false;
  }
  return true;
}

bool pinOk(int pin, bool output, String& why) {
  if (pin < 0) return true;
  if (output ? !GPIO_IS_VALID_OUTPUT_GPIO(pin) : !GPIO_IS_VALID_GPIO(pin)) {
    why = output ? "çıkış olamaz" : "bu kartta yok";
    return false;
  }
  if (pin == PIN_BOOT) {
    why = "BOOT düğmesi";
    return false;
  }
#if CONFIG_IDF_TARGET_ESP32
  if (pin >= 6 && pin <= 11) {
    why = "flash belleğe bağlı";
    return false;
  }
#elif CONFIG_IDF_TARGET_ESP32C3
  if (pin >= 11 && pin <= 17) {
    why = "flash belleğe bağlı";
    return false;
  }
  if (pin == 18 || pin == 19) {
    why = "USB";
    return false;
  }
#elif CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
  if (pin >= 26 && pin <= 32) {
    why = "flash belleğe bağlı";
    return false;
  }
#if CONFIG_IDF_TARGET_ESP32S3
  if (pin >= 33 && pin <= 37) {
    why = "bazı modüllerde PSRAM'e bağlı";
    return false;
  }
#endif
  if (pin == 19 || pin == 20) {
    why = "USB";
    return false;
  }
#endif
  return true;
}

void apply() {
  for (int i = 0; i < L_COUNT; i++) {          // bırakılan pinler giriş olsun
    if (pins[i] < 0) continue;
    bool stillUsed = false;
    for (int k = 0; k < L_COUNT; k++)
      if (cfg.ledPin[k] == pins[i]) stillUsed = true;
    if (!stillUsed) pinMode(pins[i], INPUT);
  }
  inv = cfg.ledInv;
  for (int i = 0; i < L_COUNT; i++) {
    String why;
    pins[i] = pinUsable(cfg.ledPin[i], why) ? cfg.ledPin[i] : -1;
    if (pins[i] >= 0) {
      pinMode(pins[i], OUTPUT);
      write(i, false);
    }
  }
}

void begin() {
  apply();
  write(L_POWER, true);
}

void pulse(Id id, uint16_t ms) {
  uint32_t until = millis() + ms;
  if ((int32_t)(until - pulseUntil[id]) > 0) pulseUntil[id] = until | 1;
}

void test() { testStart = millis() | 1; }

void resetWarning(bool on) { resetWarn = on; }

void loop() {
  uint32_t now = millis();
  bool st[L_COUNT];

  if (testStart) {                             // her LED 0,5 s, sonra hepsi 0,5 s
    uint32_t t = now - testStart;
    int k = t / 500;
    if (k > L_COUNT) {
      testStart = 0;
    } else {
      for (int i = 0; i < L_COUNT; i++) write(i, k == L_COUNT || i == k);
      return;
    }
  }

  st[L_POWER] = resetWarn ? blink(now, 200) : true;

  if (Net::apActive() && WiFi.status() != WL_CONNECTED) st[L_NET] = blink(now, 250);
  else if (WiFi.status() != WL_CONNECTED) st[L_NET] = false;
  else st[L_NET] = AprsIs::verified() ? true : blink(now, 1000);

  uint32_t lb = Radio::lastByteMs();
  if (!cfg.gateOn) st[L_IGATE] = false;
  else st[L_IGATE] = (lb && now - lb < RADIO_FRESH_MS) ? true : blink(now, 1000);

  st[L_RX] = pulseUntil[L_RX] && (int32_t)(pulseUntil[L_RX] - now) > 0;
  st[L_TX] = pulseUntil[L_TX] && (int32_t)(pulseUntil[L_TX] - now) > 0;

  for (int i = 0; i < L_COUNT; i++) write(i, st[i]);
}

}  // namespace Leds
