#pragma once

// Bağlantılar: platformio.ini'de karta göre (-DPIN_RADIO_RX=... ). Varsayılan ESP32 DevKit.
#ifndef PIN_RADIO_RX
#define PIN_RADIO_RX 16   // MAX3232 R1OUT  <- telsiz Tx Veri (opsiyon 7 / mikrofon 6)
#endif
#ifndef PIN_RADIO_TX
#define PIN_RADIO_TX 17   // MAX3232 T1IN   -> telsiz Rx Veri (opsiyon 15 / mikrofon 7)
#endif
#ifndef PIN_LED
#define PIN_LED 2         // paket gelince yanıp söner; -1 = yok
#endif
#ifndef LED_ON
#define LED_ON HIGH
#endif
#ifndef PIN_BOOT
#define PIN_BOOT 0        // BOOT düğmesi: 8 s basılı tut = fabrika ayarları
#endif
