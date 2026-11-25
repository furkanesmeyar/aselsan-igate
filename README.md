# ASELSAN iGate (ESP32)

[yATOLYE yazılımlı](https://github.com/barisdinc/ASELSAN_4000) ASELSAN 4021 / 4025 araç telsizini düşük maliyetli bir **APRS iGate + digipeater** istasyonuna çeviren ESP32 yazılımı.

```
RF 144.800 ──► ASELSAN 4021/4025 ──RS232 9600 8N1──► MAX3232 ──► ESP32 ──WiFi──► APRS-IS
               (çözer, DG açıksa                                   │
                RF'te tekrarlar)  ◄──── ayar (DG/TR) ──────────────┘ web paneli, istasyon ekranı
```

- **iGate (RF → internet):** Telsiz APRS ekranındayken çözdüğü her paketi seri porttan TNC2 satırı olarak verir. ESP32 bu satırları süzer, `qAR,<çağrı>` ekler ve APRS-IS'e gönderir.
- **Digipeater (RF → RF):** Tekrarı telsizin kendisi yapar (`APRS DG`). ESP32 bu ayarı web panelinden açıp kapatabilir. Ayar telsizin EEPROM'una yazılır ve telsiz yeniden başlar.
- **Web paneli (`/`):** Durum, sayaçlar, harita, istasyon listesi ve paket günlüğü.
- **İstasyon ekranı (`/ekran`):** Kulüp veya istasyonda TV ya da monitöre yansıtmak için tam ekran sayfa. Harita, son duyulan istasyonlar, durum ışıkları ve saat içerir. Dokunmadan çalışır.
- **Ayarlar (`/ayar`):** Çağrı işareti, konum (haritadan seçilebilir), APRS-IS, telsiz ayarları, WiFi, şifre ve web üzerinden yazılım güncelleme.

## Malzeme

| Parça | Not |
|---|---|
| ESP32 kartı | ESP32 DevKit, ESP32-S2, ESP32-S3 ya da ESP32-C3 (en az 4 MB flash); pinler aşağıda |
| MAX3232 modülü (TTL ↔ RS232) | **3,3 V ile beslenmeli** (5 V ile beslenirse ESP32 girişine 5 V gelir) |
| 12 V → 5 V düşürücü (mini buck, ≥ 500 mA) | Telsizin opsiyon konnektöründen besleme için |
| DB15 erkek konnektör + kablo | Telsizin arka opsiyon konnektörü |

Telsizin seri hatları **RS232 seviyesindedir**. ESP32'ye doğrudan bağlanırsa ESP32 zarar görür, mutlaka MAX3232 kullanın.

## Bağlantı

Arka **opsiyon konnektörü** veri, toprak ve anahtarlı beslemeyi birlikte verir. Bu bağlantıda ESP32 telsizle birlikte açılıp kapanır.

```
Telsiz opsiyon (15 pin)          MAX3232 modülü (VCC = 3,3 V)        ESP32 DevKit
  7  Tx Veri (RS232 çıkış) ────► R1IN          R1OUT ──────────────►  GPIO16 (RX2)
 15  Veri girişi (RS232)   ◄──── T1OUT         T1IN  ◄──────────────  GPIO17 (TX2)
  1  Toprak ─────────────────── GND            VCC   ◄──────────────  3V3
                                                GND   ───────────────  GND
  2  SW 13,2 V (en çok 1 A) ──► [buck 13,2 → 5 V] ───────────────────►  5V / VIN
  1  Toprak ──────────────────► [buck GND] ──────────────────────────►  GND
```

Karta göre pinler (`platformio.ini`):

| Kart | Ortam | Telsizden gelen (RX) | Telsize giden (TX) | LED | BOOT |
|---|---|---|---|---|---|
| ESP32 DevKit (WROOM / WROVER) | `esp32` | GPIO16 | GPIO17 | GPIO2 | GPIO0 |
| ESP32-S2 (Lolin S2 mini) | `esp32s2` | GPIO16 | GPIO17 | GPIO15 | GPIO0 |
| ESP32-S3 DevKitC-1 | `esp32s3` | GPIO16 | GPIO17 | yok | GPIO0 |
| ESP32-C3 (DevKitM-1, Super Mini) | `esp32c3` | GPIO4 | GPIO5 | GPIO8 | GPIO9 |

ESP32-C6 için Arduino 3.x gerekiyor; şimdilik desteklenmiyor.

**Mikrofon konnektörü** de kullanılabilir: pin 6 Tx Veri, pin 7 Rx Veri, pin 8 toprak. Bu durumda ESP32'yi USB'den besleyin. Pin 3'teki 10 V'u kullanmayın.

- Yalnız iGate için **telsiz Tx → ESP32 RX** hattı yeterlidir.
- **ESP32 TX → telsiz Rx** hattı telsiz ayarlarını okumak ve digipeater'ı panelden açıp kapatmak için gerekir.
- Bu hat bağlıyken aynı uca GPS bağlamayın. Sabit iGate'te GPS'e gerek yoktur; iGate konumu ayarlardan girilir.

## Telsizin hazırlanması

1. Telsizde yATOLYE **AT V0-35** ya da daha yeni bir yazılım olmalı.
2. Programlama sayfasından (APRS sekmesi) telsizin çağrı işaretini ve konumunu girin.
3. Menüde **`APRS IG*`** açık olsun (varsayılan olarak açık).
4. `[m]` dört kez, ardından `[s]` ile **APRS ekranına** girin. Ekranda `APRS AKT` görünür. Telsiz bu ekranda kapatılırsa açılışta da bu ekrana döner.

## Yazılımın yüklenmesi

[PlatformIO](https://platformio.org/) ile:

```bash
pio run -e esp32 -t upload     # kartınıza göre: esp32, esp32s2, esp32s3, esp32c3
pio device monitor             # seri günlük (115200)
```

Her derleme `.pio/build/<kart>/` altında iki dosya üretir:

- `firmware.bin`: Uygulama. **Ayarlar → Sistem → Yazılım güncelleme** ile web üzerinden yüklenir.
- `aselsan-igate-<sürüm>-<kart>.bin`: Tek parça kalıp. Boş bir karta `esptool.py write_flash 0x0 <dosya>` ile ya da bir web yükleyiciyle yazılır.

Bütün kartları derleyip tek parça dosyaları ve `manifest.json`'u bir klasöre toplamak için:

```bash
python3 tools/dist.py --out <klasör> [--kanal kararli|beta]
```

`web/` klasöründeki sayfalar derleme sırasında gzip'lenip yazılıma gömülür (`tools/web2h.py`). Ayrı bir dosya sistemi yüklemeye gerek yoktur.

## İlk kurulum

1. ESP32 ilk açılışta **`ASELSAN-iGate-xxxx`** adlı WiFi ağını açar. Şifre `aselsan4000`.
2. Bu ağa bağlanınca telefon kurulum sayfasını kendiliğinden açar. Açmazsa `http://192.168.4.1/ayar` adresine gidin. Kullanıcı adı `admin`, şifre `aselsan`.
3. Sırayla şunları girin:
   - **Çağrı işareti:** iGate için genellikle `-10` kullanılır, ör. `TA1XF-10`. Passcode boş bırakılırsa otomatik hesaplanır.
   - **Konum**
   - **WiFi**
4. Kaydedince cihaz yeniden başlar ve ev ağına bağlanır. Panel `http://igate.local` adresinde açılır.
5. **Yönetici şifresini değiştirin.**

Ağa bağlanamazsa cihaz 20 saniye sonra kurulum ağını yeniden açar. Şifreyi unutursanız, cihaz çalışırken **BOOT** düğmesini 8 saniye basılı tutun; tüm ayarlar silinir.

## İstasyon ekranı

TV'ye bağlı bir bilgisayarda, Raspberry Pi'de ya da akıllı TV tarayıcısında `http://igate.local/ekran` adresini açıp tam ekrana alın (F11).

| Adres | Ne yapar |
|---|---|
| `/ekran` | Koyu tema, yalnız RF'ten duyulan istasyonlar, son 6 saat |
| `/ekran?tema=acik` | Açık tema |
| `/ekran?is=1` | APRS-IS'ten gelen çevre istasyonları da haritada |
| `/ekran?saat=24` | Haritada son 24 saat |

Haritada iGate'in doğrudan duyduğu istasyonlar yeşil kesikli çizgiyle bağlanır. Böylece kapsama alanı görünür.

## Haritada telsiz ve iGate

Telsizin ve iGate'in çağrı işaretleri farklıysa (ör. telsiz `TA1XF-7`, iGate `TA1XF-10`) aprs.fi'de iki ayrı istasyon görünür:

- **Telsiz:** TR ya da DG açıkken kendi konumunu RF'te gönderir. Bu paket haritaya ancak onu duyan **başka** bir iGate üzerinden ulaşır, çünkü telsiz kendi gönderdiğini seri porta yazmaz.
- **iGate:** Kendi konumunu internetten doğrudan APRS-IS'e gönderir.

Tek istasyon görünmesi için iGate'e telsizin çağrı işaretini verin. **Ayarlar → Telsiz → Telsizden oku → Bu çağrı işaretini iGate için de kullan**. Digipeater açıksa sembol `I#` (iGate + digi) önerilir.

## iGate kuralları

APRS-IS iGate kurallarına göre şu paketler **aktarılmaz**:

- Yolunda `TCPIP`, `TCPXX`, `NOGATE`, `RFONLY` ya da `qA?` bulunanlar
- Genel sorgular (`?`)
- Son 30 saniyede aynı gönderen, hedef ve bilgi alanıyla aktarılmış olanlar (doğrudan ve digi üzerinden gelen kopyalar)

Üçüncü taraf paketlerinde (`}`) iç paket aktarılır. iGate kendi konumunu belirlenen aralıkta (varsayılan 20 dakika) APRS-IS'e gönderir. Sembol `R&` (yalnız alan iGate) olarak gelir; digipeater da açıksa `I#` seçilebilir.

## Sınırlar

- **İnternetten RF'e (IS → RF) aktarım yok.** Telsiz yazılımında seri porttan paket gönderme (KISS vb.) olmadığı için APRS-IS'ten gelen mesajlar RF'e verilemez. Bunun için yATOLYE yazılımına seri gönderme eklenmesi gerekir.
- **RSSI yok.** Paket sinyal gücü bilinmez.
- **Uzun paketlerin sonu kesilebilir.** Telsizin tamponu yaklaşık 140 bayt.
- **Bazı paketler seri porta düşmeyebilir.** Telsiz bir satırı seri porta yazarken gelen paket kayıt dışı kalır.
- **Telsiz ayarını değiştirme deneyseldir.** Ayarı okuma ve yazma, telsiz APRS ekranındayken servis protokolüyle yapılıyor. Yazma geri okunarak doğrulanıyor, sonra telsiz yeniden başlatılıyor. İlk denemeyi telsizin EEPROM yedeğini aldıktan sonra yapın.

## Kaynak düzeni

| Dosya | İçerik |
|---|---|
| `src/radio.*` | Telsiz seri hattı: TNC2 satırlarını ve servis protokolü çerçevelerini ayırma, EEPROM 0x6E0–0x733 okuma, 0x733 (TR/DG/IG) yazma |
| `src/aprs.*` | TNC2 ayrıştırma; konum, nesne, öğe, sıkıştırılmış ve Mic-E çözme |
| `src/igate.*` | Aktarma kuralları, tekrar süzgeci, istasyon tablosu, beacon |
| `src/aprsis.*` | APRS-IS istemcisi (giriş, doğrulama, yeniden bağlanma) |
| `src/net.*` | WiFi; kurulum ağı ve captive portal |
| `tools/` | `web2h.py` (sayfaları gömme), `merge.py` (tek parça .bin), `dist.py` (bütün kartlar + manifest) |
| `src/web.*` | Web sunucusu ve JSON API (`/api/durum`, `/api/istasyonlar`, `/api/log`, `/api/ayar`, `/api/telsiz/*`) |
| `web/` | Panel, ekran ve ayar sayfaları (Leaflet + OpenStreetMap) |

Telsiz tarafının ayrıntıları ASELSAN_4000 deposunda: `ozel_firmware/ornekler/aprs_seri.inc` (seri çıkış), `aprs_ayar.inc` (TR/DG/IG), `disasm/seri_protokol.md` (servis protokolü), `docs/p4000_eeprom.md` (APRS bölümü).

## Lisans ve sorumluluk

Digipeater ve iGate kendiliğinden çalışan istasyonlardır. Yalnız amatör telsiz lisansıyla ve izinli APRS frekansında kullanın.
