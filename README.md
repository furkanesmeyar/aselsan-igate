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
- **RF'e gönderme (telsiz AT V0-37+):** APRS-IS'ten gelen mesajları RF'te duyulan istasyonlara telsizden basar; uzaklık ve süre sınırı ayarlanır.
- **Nesneler:** Toplantı yeri, röle gibi APRS nesnelerini APRS-IS'e ve/veya RF'e yayımlar.
- **Durum LED'leri:** Güç, internet, iGate, RX ve TX; pinler arayüzden seçilir.

**Tarayıcıdan yükle:** [services.furkanesmeyar.tr/aselsan-igate](https://services.furkanesmeyar.tr/aselsan-igate/). Program kurmadan, Chrome ya da Edge ile kartı USB'den bağlayıp tek tıkla yükleyin (ESP32, S2, S3, C3).

![Web paneli](docs/img/panel.png)

<sub>Görsellerdeki istasyonlar ve sayılar örnek veridir.</sub>

## İçindekiler

- [Malzeme](#malzeme)
- [Bağlantı](#bağlantı)
  - [Yazılım çözücü için ses girişi (ESP32-C3, isteğe bağlı)](#yazılım-çözücü-için-ses-girişi-esp32-c3-isteğe-bağlı)
- [Telsizin hazırlanması](#telsizin-hazırlanması)
- [Yazılımın yüklenmesi](#yazılımın-yüklenmesi)
  - [Tarayıcıdan (önerilen)](#tarayıcıdan-önerilen)
  - [PlatformIO ile (geliştirme)](#platformio-ile-geliştirme)
- [İlk kurulum](#i̇lk-kurulum)
- [İstasyon ekranı](#i̇stasyon-ekranı)
- [Haritada telsiz ve iGate](#haritada-telsiz-ve-igate)
- [iGate kuralları](#igate-kuralları)
- [RF'e gönderme (telsiz yATOLYE AT V0-37 ve sonrası)](#rfe-gönderme-telsiz-yatolye-at-v0-37-ve-sonrası)
- [Durum LED'leri](#durum-ledleri)
- [Nesneler](#nesneler)
- [Uyarı istasyonlarını RF'e aktarma](#uyarı-istasyonlarını-rfe-aktarma)
- [Sınırlar](#sınırlar)
- [Kaynak düzeni](#kaynak-düzeni)
- [Telsiz yazılımı AT V0-38 (TXR)](#telsiz-yazılımı-at-v0-38-txr)
- [Lisans ve sorumluluk](#lisans-ve-sorumluluk)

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

Karta göre varsayılan pinler (`platformio.ini`). Telsiz pinleri sonradan web arayüzünden (**Ayarlar › Telsiz › Bağlantı pinleri**) değiştirilebilir, yeniden derleme gerekmez:

| Kart | Ortam | Telsizden gelen (RX) | Telsize giden (TX) | LED | BOOT |
|---|---|---|---|---|---|
| ESP32 DevKit (WROOM / WROVER) | `esp32` | GPIO16 | GPIO17 | GPIO2 | GPIO0 |
| ESP32-S2 (Lolin S2 mini) | `esp32s2` | GPIO16 | GPIO17 | GPIO15 | GPIO0 |
| ESP32-S3 DevKitC-1 | `esp32s3` | GPIO16 | GPIO17 | yok | GPIO0 |
| ESP32-C3 (DevKitM-1, Super Mini) | `esp32c3` | GPIO5 | GPIO6 | GPIO8 | GPIO9 |

ESP32-C6 için Arduino 3.x gerekiyor; şimdilik desteklenmiyor.

**Mikrofon konnektörü** de kullanılabilir: pin 6 Tx Veri, pin 7 Rx Veri, pin 8 toprak. Bu durumda ESP32'yi USB'den besleyin. Pin 3'teki 10 V'u kullanmayın.

- Yalnız iGate için **telsiz Tx → ESP32 RX** hattı yeterlidir.
- **ESP32 TX → telsiz Rx** hattı telsiz ayarlarını okumak ve digipeater'ı panelden açıp kapatmak için gerekir.
- Bu hat bağlıyken aynı uca GPS bağlamayın. Sabit iGate'te GPS'e gerek yoktur; iGate konumu ayarlardan girilir.

### Yazılım çözücü için ses girişi (ESP32-C3, isteğe bağlı)

Telsizin kendi APRS çözücüsü bazı cihazların paketlerini kaçırabiliyor. Opsiyon konnektöründeki ses çıkışı ESP'ye bağlanırsa ESP paketleri kendisi de çözer (Bell 202 AFSK, tamsayı DSP). Telsizin çözdükleriyle birlikte aktarır; aynı paketi ikisi de çözerse bir kez aktarılır. Gönderme yine telsizdedir. Bacak 4'teki ses susturmadan önce alınır ve APRS ekranında da gelir.

```
Opsiyon bacak 4 (ses, 600 Ω) ──┤├── 10 kΩ ──┬──── GPIO0 (ADC)
                            100 nF          ├── 10 kΩ ── 3,3 V
                                            └── 10 kΩ ── GND
Opsiyon bacak 10 (susturma, açık kollektör) ─────── GPIO10 (isteğe bağlı, tanı)
Opsiyon bacak 1 (toprak) ─────────────────────────── GND
```

**ESP destekli digipeater:** telsizin çözemediği paketleri ESP çözer ve telsizin digi kurallarıyla (WIDE1-1, WIDE2-N, kendi çağrısı; kendi paketi, yolda zaten tekrarlanmış ve son 30 s'de tekrarlanmış olanlar hariç) yolunu düzenleyip telsize `TXR:` komutuyla verir. Paket gönderenin kendi çağrısıyla, `ÇAĞRI*` yoluyla çıkar. ESP paketi 2 s bekletir; telsiz aynı paketi kendisi çözdüyse (seri porttan verdiyse) bırakır. İnternet gerekmez. Telsiz yazılımı **AT V0-38** (`TXR:` komutu) ve telsizde APRS DG + IG açık olmalı.

Ayarlar › **Yazılım çözücü** kartında açılıp kapatılır; aynı yerde "yalnız telsiz / yalnız ESP / ikisi de" sayaçları görünür. Panel günlüğünde ESP'nin çözdüğü paketler **ESP** etiketiyle işaretlenir. **Telsiz ses girişi (tanı)** kartı seviyeyi ölçer ve WAV kaydı alır. Şimdilik yalnız `esp32c3` ortamında.

**Bit düzeltme** (varsayılan açık): Çözücü her ton kararının ne kadar emin olduğunu tutar. CRC'si tutmayan, önünde gerçek bir ön ek (art arda en az 4 bayrak) olan çerçevede en zayıf 12 tondan birini ya da ikisini ters çevirerek CRC'yi tutturmayı dener. NRZI'de bir ton hatası yan yana iki biti bozar. CRC doğrusal olduğu için deneme ucuzdur. Kurtarılan çerçeve, ancak sıkı bir APRS sağlamlık denetiminden geçerse kabul edilir: UI/F0, adreslerde yalnız büyük harf ve rakam, gönderende hem harf hem rakam, bilgi alanı yazdırılabilir. FM kanal benzetiminde 8 dB CNR'de alınan paket oranını %52'den %73'e, 7 dB'de %5'ten %15'e çıkarır; bu yaklaşık 0,5–1 dB kazanç demek. Sınamada 9000 zayıf pakette ve 50 dakika gürültüde hiç yanlış paket geçmedi; yalnız bütün konumları denemek daha çok paket kurtarıyordu ama yanlış paket geçiriyordu. Kurtarılan paketler günlükte **ESP · düzeltildi** etiketiyle görünür; ayar kartından kapatılabilir.

## Telsizin hazırlanması

1. Telsizde yATOLYE **AT V0-35** ya da daha yeni bir yazılım olmalı. RF'e gönderme için **AT V0-37** ve sonrası, ESP destekli digipeater için **AT V0-38** gerekir ([telsiz/](telsiz/), aşağıya bakın).
2. Programlama sayfasından (APRS sekmesi) telsizin çağrı işaretini ve konumunu girin.
3. Menüde **`APRS IG*`** açık olsun (varsayılan olarak açık).
4. `[m]` dört kez, ardından `[s]` ile **APRS ekranına** girin. Ekranda `APRS AKT` görünür. Telsiz bu ekranda kapatılırsa açılışta da bu ekrana döner.

## Yazılımın yüklenmesi

### Tarayıcıdan (önerilen)

1. Masaüstü **Chrome** ya da **Edge** ile **[web yükleyiciyi](https://services.furkanesmeyar.tr/aselsan-igate/)** açın.
2. Kartı veri aktarabilen bir USB kablosuyla bağlayın.
3. Kartı seçin (ya da "Otomatik" bırakın), kanalı seçin (**Kararlı** önerilir) ve **Bağlan ve yükle**'ye basın. Açılan pencereden kartın portunu seçin.
4. Yükleme bitince kart yeniden başlar ve `ASELSAN-iGate-xxxx` kurulum ağını açar (şifre `aselsan4000`). Bu ağa bağlanıp `http://192.168.4.1` adresinden ayarları yapın.

Kart port listesinde görünmüyorsa: USB sürücüsünü (CP210x / CH340) kurun ya da kartın BOOT düğmesine basılı tutarak USB'ye takın.

### PlatformIO ile (geliştirme)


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

Ayarlar → **Telsiz** bölümü telsizin APRS ayarlarını okur; digipeater (DG) ve izleyici (TR) buradan açılıp kapatılır:

![Telsiz ayarları](docs/img/ayar-telsiz.png)


## İstasyon ekranı

TV'ye bağlı bir bilgisayarda, Raspberry Pi'de ya da akıllı TV tarayıcısında `http://igate.local/ekran` adresini açıp tam ekrana alın (F11).

| Adres | Ne yapar |
|---|---|
| `/ekran` | Koyu tema, son 6 saat. APRS-IS istasyonları paneldeki **APRS-IS istasyonları** kutusuna göre gösterilir |
| `/ekran?tema=acik` | Açık tema |
| `/ekran?is=1` / `?is=0` | Paneldeki ayardan bağımsız olarak APRS-IS istasyonlarını hep göster / hiç gösterme |
| `/ekran?saat=24` | Haritada son 24 saat |

Paneldeki haritanın üstündeki **APRS-IS istasyonları** kutusu cihaza kaydedilir (yönetici şifresi sorulabilir): APRS-IS'ten gelen çevre istasyonları (filtre, ör. `m/30`) panelde ve istasyon ekranında soluk simgeyle görünür.

Haritada iGate'in doğrudan duyduğu istasyonlar yeşil kesikli çizgiyle bağlanır. Böylece kapsama alanı görünür.

![İstasyon ekranı](docs/img/ekran.png)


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

Üçüncü taraf paketlerinde (`}`) iç paket aktarılır. iGate kendi konumunu belirlenen aralıkta (varsayılan 20 dakika) APRS-IS'e gönderir. Sembol `R&` (yalnız alan iGate) olarak gelir. IS → RF açıksa `I&`, digipeater da açıksa `I#` seçilebilir.

## RF'e gönderme (telsiz yATOLYE AT V0-37 ve sonrası)

[ASELSAN_4000 PR #1](https://github.com/barisdinc/ASELSAN_4000/pull/1) ile telsiz yazılımına seri porttan gönderme eklendi. Telsiz APRS ekranındayken seri porta `TX:<bilgi alanı>` satırı gelirse paketi kendi çağrısıyla gönderir:

```
<telsizin çağrısı>>APIZCI,WIDE2-1:<bilgi alanı>
```

Her satıra `TX:OK`, `TX:MESGUL` ya da `TX:HATA` ile cevap verir. iGate satırları sıraya koyar, `MESGUL` gelince bekleyip yeniden dener (en çok 8 kez), 15 saniyede cevap gelmezse bırakır. Eski yazılımlı telsiz cevap vermez; panelde "cevap yok" görünür, RF → APRS-IS aktarımı etkilenmez.

Ayarlar → **RF'e gönderme** bölümünde, ikisi de varsayılan olarak kapalı:

- **APRS-IS → RF mesaj aktarımı.** Yalnız mesajlar (`:ALICI    :metin`, ack/rej dahil), alıcı RF'te duyulmuşsa aktarılır. Ayarlanabilenler: alıcının en çok kaç dakika önce duyulduğu (varsayılan 30, 5–180), iGate'e en çok kaç km uzakta olduğu (varsayılan 0 = sınır yok; konumu bilinmeyen alıcı yakın sayılır) ve yalnız doğrudan (digi'siz) duyulan alıcılar. Gönderen RF'te duyuluyorsa, yolunda `TCPXX` / `NOGATE` / `RFONLY` / `qAX` varsa aktarılmaz. Mesajı aktarılan gönderenin sonraki konum paketi 30 dakika içinde bir kez aktarılır. Paketler üçüncü taraf biçiminde gider: `}TA1ABC-9>APDR16,TCPIP,TA1XF-10*::TA1XF-7  :merhaba{12`. En çok 6 paket art arda, sonra 10 saniyede bir. APRS-IS sunucusu, iGate'in RF'ten aktardığı istasyonlara gelen mesajları filtreden bağımsız olarak gönderir.
- **RF beacon.** iGate konumu, sembolü ve yorumu telsizin çağrısıyla RF'te gönderilir.
- **Deneme paketi.** Bağlantıyı ve telsiz yazılımını sınamak için elle bir bilgi alanı gönderilir.

Sınırlar: bilgi alanı en çok 115 karakter (üçüncü taraf başlığıyla birlikte), yalnız ASCII. Uzun ya da Türkçe harfli mesajlar aktarılmaz, günlükte "uygun değil" görünür. Çağrı ve yol (`WIDE2-1`) telsizde sabittir. Telsiz satırı alırken duyduğu paket kaybolur (yaklaşık 0,1 s).

![RF'e gönderme ayarları](docs/img/ayar-rf.png)


## Durum LED'leri

Beş LED isteğe bağlıdır. Pinleri **Ayarlar → LED'ler** bölümünden seçilir, yeniden derleme gerekmez. Bağlantı: GPIO → 330 Ω direnç → LED (+), LED (−) → GND.

| LED | Yanık | Yavaş yanıp söner | Hızlı yanıp söner | Sönük |
|---|---|---|---|---|
| Güç | çalışıyor | | BOOT basılı (bırakılmazsa 8 s'de ayarlar silinir) | |
| İnternet | APRS-IS bağlı | WiFi var, APRS-IS yok | kurulum ağı açık | WiFi yok |
| iGate | telsizden son 30 dk'da veri geldi | telsizden veri yok | | aktarma kapalı |
| RX | RF'ten her pakette kısa yanar | | | |
| TX | APRS-IS'e her gönderimde kısa, telsiz RF'te gönderince uzun yanar | | | |

Önerilen pinler ("Önerilen pinler" düğmesi bunları doldurur):

| Kart | Güç | İnternet | iGate | RX | TX |
|---|---|---|---|---|---|
| ESP32 DevKit | 25 | 26 | 27 | 32 | 33 |
| ESP32-C3 Super Mini | 0 | 1 | 3 | 6 | 7 |
| ESP32-S2 Mini | 3 | 5 | 7 | 9 | 11 |
| ESP32-S3 DevKitC | 4 | 5 | 6 | 7 | 15 |

Fabrika ayarında yalnız kart üstü LED, RX LED'i olarak kullanılır. Telsiz hattı, BOOT, USB ve flash pinleri seçilemez. "LED'leri sına" düğmesi LED'leri sırayla yakar. Panelin Cihaz kartında aynı durumlar sanal LED olarak da görünür.

![LED ayarları](docs/img/ayar-led.png)


## Nesneler

Ayarlar → **Nesneler** bölümünden en çok 10 APRS nesnesi tanımlanabilir: toplantı yeri, röle, etkinlik, acil durum noktası gibi. Her nesne için:

- ad (en çok 9 karakter), konum (haritaya tıklayarak), sembol, yorum (en çok 43 karakter; Türkçe harfler ASCII'ye çevrilir)
- gönderim aralığı (10–1440 dakika, 0 = yalnız "Gönder" düğmesiyle)
- **APRS-IS'e** (iGate çağrısıyla: `TA1XF-10>APZAIG,TCPIP*:;TOPLANTI *211030z4051.27N/02638.41E[Pazar 10:00`) ve/veya **RF'e** (telsizin çağrısıyla, AT V0-37+)
- "Yayında" kutusu

Nesne silinince, kapatılınca ya da adı değişince eski hali "silinmiş nesne" (`_`) olarak bir kez gönderilir ve haritalardan kalkar. Zaman damgası NTP'den alınır; saat alınamadıysa `111111z` gider. Liste kalıcıdır (NVS), fabrika ayarlarıyla silinir. Panel haritasında kendi nesneleri mor etiketle görünür.

İki yol birden açıksa aprs.fi'de nesnenin sahibi iki çağrı arasında gidip gelebilir. iGate ile telsiz aynı çağrıyı kullanıyorsa sorun olmaz.

![Nesneler](docs/img/ayar-nesneler.png)


## Uyarı istasyonlarını RF'e aktarma

Ayarlar › RF'e gönderme › **Uyarı istasyonlarını RF'e aktar**: listedeki istasyonların (ör. `YM2UDM`) APRS-IS'teki her paketi (deprem / fırtına nesneleri, bültenler, konum, hava durumu) telsizden RF'e aktarılır. Çağrılar APRS-IS filtresine kendiliğinden eklenir (`b/...`). Aynı paket en erken ayarlanan sürede (varsayılan 10 dk) bir yeniden gönderilir; içeriği değişen paket hemen gider. Türkçe harfler ASCII'ye çevrilir, 115 karakteri aşan paketin sonu kesilir. Hız sınırı IS → RF mesajlarıyla ortaktır.

## Sınırlar

- **İnternetten RF'e aktarım telsiz yazılımına bağlı.** AT V0-35 / V0-36'da yoktur; yukarıdaki bölüme bakın.
- **RSSI yok.** Paket sinyal gücü bilinmez.
- **Uzun paketlerin sonu kesilebilir.** Telsizin tamponu yaklaşık 140 bayt.
- **Bazı paketler seri porta düşmeyebilir.** Telsiz bir satırı seri porta yazarken gelen paket kayıt dışı kalır.
- **Telsiz ayarını değiştirme deneyseldir.** Ayarı okuma ve yazma, telsiz APRS ekranındayken servis protokolüyle yapılıyor. Yazma geri okunarak doğrulanıyor, sonra telsiz yeniden başlatılıyor. İlk denemeyi telsizin EEPROM yedeğini aldıktan sonra yapın.

## Kaynak düzeni

| Dosya | İçerik |
|---|---|
| `src/radio.*` | Telsiz seri hattı: TNC2 satırlarını ve servis protokolü çerçevelerini ayırma, EEPROM 0x6E0–0x733 okuma, 0x733 (TR/DG/IG) yazma, `TX:` gönderim kuyruğu |
| `src/aprs.*` | TNC2 ayrıştırma; konum, nesne, öğe, sıkıştırılmış ve Mic-E çözme |
| `src/igate.*` | Aktarma kuralları (RF → IS, IS → RF), tekrar süzgeci, istasyon tablosu, beacon |
| `src/afsk.*` | Yazılım AFSK çözücü (bant geçiren ön süzgeç, 1200 / 2200 Hz ilişkilendirici, yedi karar verici, zayıf ton bit düzeltmesi, DPLL, HDLC, AX.25 → TNC2) |
| `src/audio.*` | Ses girişi: sürekli ADC (DMA, 19200 örnek/s) görevi, çözücü, web için dinleme musluğu |
| `src/radiofw.*` | Telsiz yazılımını seri porttan (servis yükleyicisi) yazma |
| `src/leds.*` | Durum LED'leri (pinler ayarlardan), `src/pins.h` kart pinleri |
| `src/objects.*` | Nesneler: kalıcı liste, zamanlama, APRS-IS / RF gönderimi, silme paketi |
| `src/aprsis.*` | APRS-IS istemcisi (giriş, doğrulama, yeniden bağlanma) |
| `src/net.*` | WiFi; kurulum ağı ve captive portal |
| `tools/` | `web2h.py` (sayfaları gömme), `merge.py` (tek parça .bin), `dist.py` (bütün kartlar + manifest) |
| `src/web.*` | Web sunucusu ve JSON API (`/api/durum`, `/api/istasyonlar`, `/api/log`, `/api/ayar`, `/api/telsiz/*`, `/api/nesne*`) |
| `web/` | Panel, ekran ve ayar sayfaları (Leaflet + OpenStreetMap) |

Telsiz tarafının ayrıntıları ASELSAN_4000 deposunda: `ozel_firmware/ornekler/aprs_seri.inc` (seri çıkış), `aprs_ayar.inc` (TR/DG/IG), `aprs_tx.inc` (seri gönderme, PR #1), `disasm/seri_protokol.md` (servis protokolü), `docs/p4000_eeprom.md` (APRS bölümü).

## Telsiz yazılımı AT V0-38 (TXR)

[`telsiz/`](telsiz/) klasöründe ESP destekli digipeater için gereken telsiz yazılımı bulunur. Bu yazılım ASELSAN 4021 / 4025'in (YA4000S) yATOLYE frekans yazılımıdır. [ASELSAN_4000 PR #1](https://github.com/barisdinc/ASELSAN_4000/pull/1)'deki AT V0-37'nin üstüne `TXR:` komutu eklenmiştir:

| Dosya | Ne |
|---|---|
| `YA4000S_FREKANS_YATOLYE_V0-38_TXR.bin` | Programlayıcıyla ya da panelden (Ayarlar → Telsiz yazılımı, seri porttan güncelleme) yüklenecek kalıp, 128 KB. sha256 `c57bf506d817700c60d86ecb325bbf3cfc6d75e841b7da09b0de213532dec71b` |
| `YA4000S_FREKANS_YATOLYE_V0-38_TXR.HEX` | Aynı yazılımın Motorola S-kaydı biçimi. sha256 `8dcc1c602b7b2640a2a8c8a9235c7adbd05bc250b2dbe7bda94257b79e41e217` |
| `V0-38_TXR.patch` | Kaynak değişikliği (`ozel_firmware/ornekler/aprs_tx.inc`). PR #1'in `seri-tx` dalına `git apply` ile uygulanır |

**`TXR:<onaltılık>` komutu:** FCS'siz ham AX.25 çerçevesi alır (16–138 bayt). Telsiz FCS'yi ekler ve `TX:` ile aynı yoldan gönderir. Cevap olarak `TX:OK`, `TX:MESGUL` ya da `TX:HATA` döner. ESP, telsizin kaçırdığı paketleri bu komutla, gönderenin kendi çağrısı ve telsizin digi kurallarına göre düzenlenmiş yoluyla tekrarlatır. `TX:` ve bunun dışındaki her şey V0-37 ile aynıdır.

**Sınama:** Değişiklik ASELSAN_4000 simülatöründe sınandı. Sonuçlar:

- `TXR` için 34/34 sınama geçti.
- `TX` için 27/27 sınama geçti.
- Telsizin digi kurallarıyla ESP'ninki 32/32 durumda aynı sonucu verdi.
- ESP ve telsiz birlikte uçtan uca sınandı.
- ESP üzerinden yazma benzetiminde flaş farkı 0 bayt çıktı.

Gerçek telsizde de denendi. Yazılım telsizin ROM'unun değiştirilmiş bir kopyasıdır. ASELSAN_4000 projesinin [BSD 3-Clause lisansına](https://github.com/barisdinc/ASELSAN_4000/blob/master/LICENSE) tabidir, bu deponun MIT lisansı kapsamında değildir.

> **Uyarı:** Telsize yazılım yüklemek, telsizin çalışmamasına ya da ayarlarının kaybolmasına yol açabilir. Yüklemeden önce telsizin EEPROM'unun yedeğini programlama yazılımıyla alın. Yazılımı ve sha256 değerini doğrulayın, yükleme sırasında beslemeyi kesmeyin.

## Lisans ve sorumluluk

**Bu depodaki yazılımların ve telsiz yazılımının kullanımı, telsize ya da ESP'ye yapılan her türlü yükleme, değişiklik, bağlantı ve lehim işlemi tamamen kullanıcının kendi sorumluluğundadır.** Yazarlar; telsizde, ESP'de ya da başka bir cihazda oluşabilecek arızadan, veri ya da ayar kaybından, garanti kaybından, yanlış yayından ve mevzuata aykırı kullanımdan sorumlu tutulamaz. ASELSAN bu projeyle ilgili değildir ve projeyi desteklemez.


Digipeater ve iGate kendiliğinden çalışan istasyonlardır. Yalnız amatör telsiz lisansıyla ve izinli APRS frekansında kullanın. İstasyonun yaptığı her yayının sorumluluğu, lisans sahibi olarak işletene aittir.

ESP yazılımı [MIT lisansı](LICENSE) ile dağıtılır: kullanabilir, değiştirebilir ve paylaşabilirsiniz; telif notunu koruyun. Yazılım "olduğu gibi" verilir, hiçbir garanti yoktur.
