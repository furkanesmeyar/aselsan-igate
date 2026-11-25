#pragma once
#include <Arduino.h>

// APRS-IS istemcisi (TCP 14580): giriş, yeniden bağlanma, satır gönderme / alma
namespace AprsIs {

typedef void (*LineCallback)(const String& line);

void loop();
void onLine(LineCallback cb);          // sunucudan gelen paket satırları (filtreye göre)
bool connected();
bool verified();                       // passcode kabul edildi
bool send(const String& line);         // CR LF eklenir
String serverName();
uint32_t connectedSinceMs();           // 0 = bağlı değil
void reconnect();                      // ayar değişince

}  // namespace AprsIs
