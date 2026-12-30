# Poo 💩 — çocuklar için konuşan kaka emojisi arkadaş

[English](README.md) · **Türkçe**

<p align="center"><img src="docs/images/poo.png" alt="Poo: kasanın 3D görüntüsü, ekranında yüzüyle" width="420"><br><sub>Kasanın 3D görüntüsü; ekranda Poo'nun kendi çizdiği yüz</sub></p>

Poo, kaka emojisi 💩 şeklinde küçük bir sesli asistan. Yapay zekâ arkadaşının tam da böyle görünmesini isteyen oğlum için yaptım.
Yüzü yuvarlak bir dokunmatik ekran. Yüzüne basılı tutup konuşursun, bırakırsın, Poo bir buçuk saniye kadar sonra neşeli bir sesle cevap verir.
Poo **Türkçe** ya da **İngilizce** konuşur.

Her şey açık: firmware, sunucu, 3D baskı kasa ve resimli bir montaj kitapçığı.

## Nasıl çalışır

```mermaid
flowchart LR
  P["Poo<br/>ESP32-S3 + yuvarlak ekran"] -- "çocuğun sesi (PCM)" --> S["Senin sunucun<br/>(Docker)"]
  S -- "ses" --> G["Gemini<br/>duyar + cevaplar"]
  G -- "duyduğu + cevap (JSON)" --> S
  S -- "cevap yazısı" --> E["ElevenLabs<br/>Poo'nun sesi"]
  E -- "ses akışı" --> S
  S -- "ses akışı (PCM)" --> P
```

- **Dinlemek ve düşünmek tek istek.** Kayıt doğrudan Gemini'ye gider; Gemini duyduğunu ve Poo'nun cevabını JSON olarak döndürür. Ayrı bir sesi yazıya çevirme adımı yok; ilk ses yaklaşık 1,2–1,6 saniyede gelir.
- **Akan ses.** ElevenLabs cevabı seslendirirken sunucu ham sesi Poo'ya akıtır. Poo 2 saniyeye kadar sesi önden biriktirir; Wi-Fi bir an takılsa da ses kesilmez.
- **Çocuğa uygun karakter.** Kısa cevaplar, basit kelimeler; korkutucu ya da yetişkin konular yok, kişisel soru yok, tehlikeli her şeyde "bir büyüğüne sor", oyuncak olduğunu dürüstçe söyler. Gemini'nin güvenlik filtreleri en sıkı ayarda.
- **Kısa hafıza.** Poo son birkaç soruyu 10 dakika hatırlar, devam soruları çalışır. Yalnızca yazı hatırlanır, ses asla.
- **Evde de dışarıda da.** Evde sunucuyla yerel ağdan konuşur. Başka bir Wi-Fi'da sunucunun HTTPS adresini kullanır (isteğe bağlı).
- **Kolay Wi-Fi kurulumu.** Tanıdık ağ bulamazsa kendi ağını açar ve ekranında QR kod gösterir. Telefonla okut, ağını seç, şifresini yaz. Poo en fazla 5 ağ hatırlar.
- **Wi-Fi'dan güncelleme** (OTA) ve uzaktan fabrika ayarı.
- **Ebeveyn kaydı.** Her konuşma (Poo'nun ne duyduğu ve ne dediği) sunucundaki bir dosyaya yazılır. İstersen kapatabilirsin.

## Donanım

| Parça | Not |
|---|---|
| [Waveshare ESP32-S3-Touch-LCD-1.28](https://www.waveshare.com/esp32-s3-touch-lcd-1.28.htm) | ESP32-S3, 16 MB flash, 2 MB PSRAM, 1,28" yuvarlak 240×240 dokunmatik ekran. Poo'nun yüzü. |
| INMP441 I2S mikrofon | |
| MAX98357A I2S amfi | 3 W D sınıfı |
| Hoparlör, 4 Ω 3 W, Ø40 × 20 mm | |
| USB-C panel soketi (2 vida delikli) | kasanın arkasındaki güç girişi |
| 470 µF kondansatör | 5 V düğümüne (çizgili bacak GND'ye) |
| Kartın ince 12 telli kablosu, jumper kablolar | masa testi için 2 mini breadboard işe yarar |
| 6 × M3 × 10 vida | 4'ü alt kapak, 2'si USB soketi için |
| USB-C kablo ve 5 V USB adaptör | Poo USB'den beslenir |
| 3D baskı kasa | gövde, ön halka, alt kapak (aşağıda) |

### Kablolama

Kartın 12 pinli soketi:

| Pin | Sinyal | Nereye |
|---|---|---|
| 1 | GND | amfi GND, USB soketi −, kondansatör − |
| 2 | VSYS (5 V) | amfi VIN, USB soketi +, kondansatör + |
| 5 | GND | mikrofon GND ve mikrofon L/R |
| 6 | 3V3 | mikrofon VDD |
| GPIO 15 | I2S saat | mikrofon SCK |
| GPIO 16 | I2S kelime seçimi | mikrofon WS |
| GPIO 17 | I2S veri girişi | mikrofon SD |
| GPIO 18 | I2S kelime seçimi | amfi LRC |
| GPIO 21 | I2S saat | amfi BCLK |
| GPIO 33 | I2S veri çıkışı | amfi DIN |

Kasada güç arkadaki USB-C soketten gelir: kartın kendi USB'sini ve arka soketi asla aynı anda takma. Amfinin GAIN ve SD pinleri boş kalır. Hoparlör tellerinden hiçbiri GND'ye değmemeli: amfinin iki çıkışı da sinyal taşır.

Adım adım, animasyonlu kablolama rehberi (her şeyi multimetreyle nasıl kontrol edeceğin dahil) **[bugrax.github.io/poo/wiring](https://bugrax.github.io/poo/wiring/?lang=tr)** adresinde (kaynağı [`docs/wiring/`](docs/wiring/index.html)).

## 3D baskı kasa

STL, 3MF ve STEP dosyaları [`hardware/print/`](hardware/print) içinde. Düzenlenebilir SolidCraft kaynağı: [`hardware/cad/poo.sc`](hardware/cad/poo.sc).

| Dosya | Parça |
|---|---|
| `poo-0-face-test` | yüz deneme dilimi: ekranın oturduğunu görmek için önce bunu bas |
| `poo-1-front-ring` | ekranı tutan ön halka |
| `poo-2-bottom-lid` | alt kapak (hoparlör ve amfi tutucu) |
| `poo-3-body` | gövde |
| `poo-assembly.step` | bütün kasa, STEP montajı |

STL ve 3MF dosyaları baskı yönünde hazır.

> **Durum:** kasa henüz deneme baskısından geçmedi. USB soketi, amfi, mikrofon ve hoparlör yuvaları yaygın parça ölçülerine göre. Kendi parçalarını ölç ve tüm gövdeden önce yüz deneme dilimini bas.

## Montaj kitapçığı

Resimli, düz paket mobilya tarzı bir kitapçık bütün yapımı anlatır: parçalar, lehim, kablolama, masa testi, multimetre kullanımı ve kasanın kapatılması.

- Türkçe: [A5](docs/booklet/poo-booklet-tr.pdf) · [A4, çift taraflı bas ve katla](docs/booklet/poo-booklet-tr-a4-fold.pdf)
- English: [A5](docs/booklet/poo-booklet-en.pdf) · [A4, print double-sided and fold](docs/booklet/poo-booklet-en-a4-fold.pdf)

Kitapçık koddan üretilir: [`docs/booklet/`](docs/booklet).

## Sunucu

Poo'nun API anahtarlarını tutan küçük bir sunucuya ihtiyacı var: evde sürekli açık duran herhangi bir makine (mini PC, Raspberry Pi, Docker çalıştıran bir NAS).
Bir [Google AI Studio](https://aistudio.google.com) API anahtarı (Gemini) ve bir [ElevenLabs](https://elevenlabs.io) API anahtarı gerekir.

```sh
cd server
cp poo.env.example poo.env && chmod 600 poo.env   # anahtarları, POO_KEY'i ve POO_LANG=tr'yi yaz
docker compose up -d --build
```

Kontrol: `curl -H "X-Poo-Key: <POO_KEY>" http://<sunucu>:8790/status`

| Ayar (`poo.env`) | |
|---|---|
| `POO_KEY` | Poo ile sunucu arasındaki ortak parola (uzun, rastgele bir şey; aynısı firmware'e de yazılır) |
| `GEMINI_API_KEY`, `ELEVENLABS_API_KEY` | API anahtarları |
| `POO_LANG` | `tr` ya da `en` |
| `POO_VOICE` | ElevenLabs ses kimliği (varsayılan: Türkçe için "Gamze", İngilizce için "Jessica") |
| `GEMINI_MODEL` | isteğe bağlı; boşsa en yeni Gemini Flash-Lite seçilir |
| `LISTENER` | `gemini` (varsayılan) ya da `whisper`: sesi evde bir [whisper.cpp](https://github.com/ggml-org/whisper.cpp) sunucusunda yazıya çevirir (`WHISPER_URL`) |
| `POO_LOG_CONVERSATIONS` | `0` yaparsan `data/conversations.jsonl` yazılmaz |

### Poo'yu evin dışında kullanmak (isteğe bağlı)

Poo'nun başka Wi-Fi ağlarında da (babaannede, telefonun hotspot'unda) çalışması için sunucuyu bir ters vekil (reverse proxy) üzerinden HTTPS ile erişilebilir yap. Poo sertifikayı firmware'deki Let's Encrypt kök sertifikalarıyla doğrular (başka bir sertifika kuruluşu kullanıyorsan onun kökünü `firmware/poo/certs.h` içine koy). Örnek nginx ayarı:

```nginx
location /poo/ {
  rewrite ^/poo(/.*)$ $1 break;
  proxy_pass http://127.0.0.1:8790;
  proxy_buffering off;            # ses üretildikçe aksın
  client_max_body_size 4m;
  proxy_read_timeout 90s;
}
```

### Ses seçmek

[`tools/poo_voice.py`](tools/poo_voice.py) ElevenLabs'te ses tasarlar ya da kütüphanedeki sesleri dener ve onları Poo'nun kendi hoparlöründe çalar; çocuğunla birlikte seçebilirsin (`POO_LANG=tr` ile Türkçe örnek cümle).

## Firmware

Arduino; ESP32 çekirdeği 3.3.x ve [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX).

```sh
cd firmware/poo
cp secrets.h.example secrets.h     # Wi-Fi (isteğe bağlı), sunucu adresi, POO_KEY, OTA ve kurulum şifreleri, dil
./flash.sh                         # derle ve USB'den yükle
./flash.sh -w                      # sonra: Wi-Fi'dan yükle (poo.local)
```

Ekran dilini de `secrets.h` seçer: Türkçe için `#define POO_LANG POO_LANG_TR`.

### İlk açılış ve Wi-Fi kurulumu

1. Poo tanıdık bir Wi-Fi bulamazsa **Poo-Kurulum** ağını açar (İngilizce ekranda **Poo-Setup**) ve ekranında QR kodu ile şifresini gösterir.
2. QR kodu telefonla okut. Kurulum sayfası açılır (açılmazsa `192.168.4.1` adresine git).
3. Wi-Fi ağını seç ve şifresini yaz. Neşeli bir melodi bağlandı demek; üzgün bir ses şifre tutmadı demek.

Ekrana hızlıca 5 kez dokunmak kurulumu her an açar ya da kapatır. `python3 tools/poo_voice.py reset` Poo'ya bütün ağları unutturur.

### Kullanım

Yüze basılı tut ve konuş. Bitince bırak. Poo biraz düşünür, sonra ağzını sesine göre oynatarak cevap verir.

## Gizlilik ve kullanım koşulları

- Çocuğunun sesi Google'a (Gemini), Poo'nun cevapları da yazı olarak ElevenLabs'e gider. **Gemini API'nin ücretsiz katmanında Google verileri ürünlerini geliştirmek için kullanabilir ve insanlar inceleyebilir.** Faturalandırma açıkken (ücretli katman) kullanmaz. Poo'nun kullanımı çok ucuza gelir.
- Konuşmalar yalnızca kendi sunucunda (`data/conversations.jsonl`) tutulur ve sunucunun günlüğünde görünür; `POO_LOG_CONVERSATIONS=0` ile kapatabilirsin.
- **Ev ağındaki trafik şifreli değil.** `SERVER_LAN_IP` tanımlıysa Poo evde sunucuyla düz HTTP ile konuşur; `POO_KEY` ve ses, Wi-Fi'ndaki herkes tarafından okunabilir. `tools/poo_voice.py` da aynı anahtarı 7000 portuna şifresiz gönderir. Her zaman HTTPS kullanması için `SERVER_LAN_IP`'yi tanımlama. İnternet üzerinden trafik her zaman sertifika kontrollü HTTPS'tir.
- Poo'yu bir çocuğa vermeden önce kullandığın servislerin koşullarını, çocuklar ve reşit olmayanlarla ilgili kuralları dahil, kontrol et. Nasıl kullandığından sen sorumlusun.

## Klasörler

```
firmware/poo/       ESP32-S3 firmware (Arduino)
server/             Python sunucu (aiohttp, Docker)
tools/              ses seçici, fabrika ayarı
hardware/print/     STL / 3MF / STEP dosyaları
hardware/cad/       kasanın SolidCraft kaynağı
docs/booklet/       montaj kitapçığı (PDF) ve üreteci
docs/wiring/        animasyonlu kablolama rehberi
```

## Lisans

[MIT](LICENSE)
