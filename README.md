# Poo 💩 — a talking poop-emoji friend for kids

**English** · [Türkçe](README.tr.md)

<p align="center"><img src="docs/images/poo.png" alt="Poo: 3D render of the case with its on-screen face" width="420"><br><sub>3D render of the case, with the face Poo draws on its screen</sub></p>

Poo is a small voice assistant shaped like the poop emoji 💩, built for my son, who wanted his AI friend to look exactly like that.
Its face is a round touch screen. Hold the face and talk, let go, and Poo answers in a cheerful voice about one and a half seconds later.
Poo speaks **English** or **Turkish**.

Everything is open: the firmware, the server, the 3D-printable case, and a picture-first assembly booklet.

## How it works

```mermaid
flowchart LR
  P["Poo<br/>ESP32-S3 + round LCD"] -- "kid's voice (PCM)" --> S["Your server<br/>(Docker)"]
  S -- "audio" --> G["Gemini<br/>hears + answers"]
  G -- "heard + reply (JSON)" --> S
  S -- "reply text" --> E["ElevenLabs<br/>Poo's voice"]
  E -- "voice stream" --> S
  S -- "voice stream (PCM)" --> P
```

- **One request to listen and think.** The recording goes straight to Gemini, which returns what it heard and Poo's reply as JSON. No separate speech-to-text step; first sound arrives in about 1.2–1.6 s.
- **Streaming voice.** ElevenLabs speaks the reply and the server streams raw PCM to Poo while it is still being generated. Poo keeps up to 2 seconds of audio buffered, so a Wi-Fi hiccup does not cut the voice.
- **Kid-safe persona.** Short answers, simple words, no scary or adult topics, no personal questions, "ask a grown-up" for anything dangerous, honest that it is a toy. Gemini's safety filters run at their strictest setting.
- **Short memory.** Poo remembers the last few questions for 10 minutes, so follow-up questions work. Only text is remembered, never audio.
- **Works at home and away.** At home Poo talks to the server over the LAN. On any other Wi-Fi it uses the server's public HTTPS address (optional).
- **Easy Wi-Fi setup.** If Poo finds no known network, it opens its own access point and shows a QR code. Scan it with a phone, pick a network, type the password. Poo remembers up to 5 networks.
- **Updates over Wi-Fi** (OTA) and a remote factory reset.
- **Parent log.** Every conversation (what Poo heard and what it said) is appended to a file on your server. You can turn this off.

## Hardware

| Part | Notes |
|---|---|
| [Waveshare ESP32-S3-Touch-LCD-1.28](https://www.waveshare.com/esp32-s3-touch-lcd-1.28.htm) | ESP32-S3, 16 MB flash, 2 MB PSRAM, 1.28" round 240×240 touch LCD. This is Poo's face. |
| INMP441 I2S microphone | |
| MAX98357A I2S amplifier | 3 W class D |
| Speaker, 4 Ω 3 W, Ø40 × 20 mm | |
| USB-C panel socket (2 screw holes) | the power input at the back of the case |
| 470 µF capacitor | on the 5 V junction (striped leg to GND) |
| The board's thin 12-wire cable, jumper wires | 2 mini breadboards help for the bench test |
| 6 × M3 × 10 screws | 4 for the bottom lid, 2 for the USB socket |
| USB-C cable and a 5 V USB power supply | Poo is powered over USB |
| 3D-printed case | body, front ring, bottom lid (see below) |

### Wiring

The board's 12-pin connector:

| Pin | Signal | Goes to |
|---|---|---|
| 1 | GND | amp GND, USB socket −, capacitor − |
| 2 | VSYS (5 V) | amp VIN, USB socket +, capacitor + |
| 5 | GND | mic GND and mic L/R |
| 6 | 3V3 | mic VDD |
| GPIO 15 | I2S clock | mic SCK |
| GPIO 16 | I2S word select | mic WS |
| GPIO 17 | I2S data in | mic SD |
| GPIO 18 | I2S word select | amp LRC |
| GPIO 21 | I2S clock | amp BCLK |
| GPIO 33 | I2S data out | amp DIN |

In the case, power comes in through the rear USB-C socket: never plug the board's own USB and the rear socket in at the same time. The amp's GAIN and SD pins stay unconnected. Neither speaker wire may touch GND: both amp outputs carry signal.

An animated, step-by-step wiring guide (with how to check everything with a multimeter) is at **[bugrax.github.io/poo/wiring](https://bugrax.github.io/poo/wiring/)** (source in [`docs/wiring/`](docs/wiring/index.html)).

## 3D-printed case

STL, 3MF and STEP files are in [`hardware/print/`](hardware/print). The editable SolidCraft source is [`hardware/cad/poo.sc`](hardware/cad/poo.sc).

| File | Part |
|---|---|
| `poo-0-face-test` | face test slice: print this first to check that the screen fits |
| `poo-1-front-ring` | front ring that holds the screen |
| `poo-2-bottom-lid` | bottom lid (speaker and amp holder) |
| `poo-3-body` | body |
| `poo-assembly.step` | the whole case as a STEP assembly |

STL and 3MF files are already oriented for printing.

> **Status:** the case has not been test-printed yet. Openings for the USB socket, amp, mic and speaker are based on typical part sizes. Measure your parts and print the face test slice before the full body.

## Assembly booklet

A picture-first, flat-pack style booklet walks through the whole build: parts, soldering, wiring, a bench test, using a multimeter, and closing the case.

- English: [A5](docs/booklet/poo-booklet-en.pdf) · [A4, print double-sided and fold](docs/booklet/poo-booklet-en-a4-fold.pdf)
- Türkçe: [A5](docs/booklet/poo-booklet-tr.pdf) · [A4, çift taraflı bas ve katla](docs/booklet/poo-booklet-tr-a4-fold.pdf)

The booklet is generated from code: see [`docs/booklet/`](docs/booklet).

## Serverless mode (Gemini Live — no server, no ElevenLabs)

If you don't want to run a backend server or pay for ElevenLabs, Poo can connect **directly from the ESP32-S3 to Gemini Live (`gemini-live-1`) over `wss://`**.

```mermaid
flowchart LR
  P["Poo<br/>ESP32-S3 + round LCD"] -- "live 16 kHz PCM (wss://)" --> G["Gemini Live API<br/>(gemini-live-1)"]
  G -- "live 24 kHz PCM (wss://)" --> P
```

- **How to enable:** in `firmware/poo/secrets.h`, set `GEMINI_API_KEY` and leave `SERVER_HOST` commented out. Mode selection is automatic (`POO_GEMINI_LIVE = 1` when `GEMINI_API_KEY` is defined without `SERVER_HOST`).
- **Low latency & warm session:** keeps a persistent TLS + WebSocket connection open across turns (with 25 s keepalive PING / 10 s PONG check, `GoAway` + session resumption, and 10-minute idle memory reset). Mic audio streams live while you hold the screen, and native **24 kHz** replies start playing as soon as 250 ms arrives into a 16 s PSRAM ring buffer.
- **Bilingual by default:** omits `languageCode` so Poo automatically matches English or Turkish (can be locked on the phone setup page or via `GEMINI_LANG_CODE`).
- **Phone setup page (`192.168.4.1`):** configure voice (all 30 standard Gemini voices + `tr-tr-tutor-1` / `tr-tr-storyteller-1` + free-text custom voice input), **Cartoon voice** pitch shift (`Off`, `+2`, `+3.5`, `+5` semitones), language/accent, model, and API key (stored in NVS, never echoed back).
- **Audition voices without a server:**
  ```sh
  python3 tools/poo_gemini_voice.py list [filter]      # lists all Gemini prebuilt voices (paginated)
  python3 tools/poo_gemini_voice.py presets            # audition playful presets on Poo
  python3 tools/poo_gemini_voice.py try Puck "Hi Poo!" # speak a test line in any voice
  ```
- **Host tests & macOS live simulator:**
  ```sh
  clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I firmware/poo tests/test_gemini_proto.cpp -o /tmp/test_gemini_proto && /tmp/test_gemini_proto
  clang++ -std=c++17 -Wall -Wextra -Werror -I firmware/poo -I /opt/homebrew/opt/openssl@3/include -L /opt/homebrew/opt/openssl@3/lib tests/test_live_mac.cpp -lssl -lcrypto -o /tmp/test_live_mac && /tmp/test_live_mac --help
  ```
- **Trade-offs vs. Server mode:** Server mode keeps your API keys off the device, lets you write parent conversation logs, and supports ElevenLabs / Whisper. Serverless mode needs no always-on server and gives lower latency with direct Gemini Live streaming, but stores `GEMINI_API_KEY` on the ESP32-S3 (and has no server-side parent log file).

> **Note:** `server/` and `tools/poo_voice.py` remain unchanged for self-hosted server mode (`SERVER_HOST` set in `secrets.h`).

## Server

Poo needs a small server that holds the API keys: any always-on machine at home (a mini PC, a Raspberry Pi, a NAS with Docker).
You need a [Google AI Studio](https://aistudio.google.com) API key (Gemini) and an [ElevenLabs](https://elevenlabs.io) API key.

```sh
cd server
cp poo.env.example poo.env && chmod 600 poo.env   # fill in the keys, POO_KEY and POO_LANG
docker compose up -d --build
```

Check it: `curl -H "X-Poo-Key: <your POO_KEY>" http://<server>:8790/status`

| Setting (`poo.env`) | |
|---|---|
| `POO_KEY` | shared secret between Poo and the server (any long random string; the same value goes into the firmware) |
| `GEMINI_API_KEY`, `ELEVENLABS_API_KEY` | API keys |
| `POO_LANG` | `en` or `tr` |
| `POO_VOICE` | ElevenLabs voice id (default: "Jessica" for English, "Gamze" for Turkish) |
| `GEMINI_MODEL` | optional; by default the newest Gemini Flash-Lite is picked |
| `LISTENER` | `gemini` (default) or `whisper`, to transcribe at home with a [whisper.cpp](https://github.com/ggml-org/whisper.cpp) server (`WHISPER_URL`) |
| `POO_LOG_CONVERSATIONS` | `0` to stop writing `data/conversations.jsonl` |

### Using Poo away from home (optional)

To let Poo work on other Wi-Fi networks (grandma's house, a phone hotspot), make the server reachable over HTTPS through a reverse proxy. Poo checks the certificate against the Let's Encrypt roots built into the firmware (for another certificate authority, put its root into `firmware/poo/certs.h`). Example nginx location:

```nginx
location /poo/ {
  rewrite ^/poo(/.*)$ $1 break;
  proxy_pass http://127.0.0.1:8790;
  proxy_buffering off;            # stream the voice as it is generated
  client_max_body_size 4m;
  proxy_read_timeout 90s;
}
```

### Picking a voice

[`tools/poo_voice.py`](tools/poo_voice.py) designs voices with ElevenLabs or tries library voices, and plays them on Poo's own speaker so you can choose with your kid.

## Firmware

Arduino, with the ESP32 core 3.3.x and the [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX).

```sh
cd firmware/poo
cp secrets.h.example secrets.h     # Wi-Fi (optional), server address, POO_KEY, OTA and setup passwords, language
./flash.sh                         # build and upload over USB
./flash.sh -w                      # later: upload over Wi-Fi (poo.local)
```

`secrets.h` also picks the screen language (`POO_LANG_EN` or `POO_LANG_TR`).

### First start and Wi-Fi setup

1. When Poo finds no known Wi-Fi, it opens the **Poo-Setup** network and shows a QR code and its password on the screen.
2. Scan the QR code with a phone. The setup page opens (if not, go to `192.168.4.1`).
3. Pick your Wi-Fi and type its password. A happy tune means Poo is connected; a sad one means the password did not work.

Tap the screen 5 times quickly to open or close setup at any time. `python3 tools/poo_voice.py reset` makes Poo forget all networks.

### Using Poo

Hold the face and talk. Let go when you are done. Poo thinks for a moment, then answers, moving its mouth with its voice.

## Privacy and terms

- Your kid's voice is sent to Google (Gemini) and Poo's replies are sent to ElevenLabs as text. On the **free tier of the Gemini API, Google may use the data to improve its products and humans may review it**. With billing enabled (paid tier) it does not. Poo's usage costs very little.
- Conversations are stored only on your own server (`data/conversations.jsonl`) and shown in its log, unless you set `POO_LOG_CONVERSATIONS=0`.
- **Home network traffic is not encrypted.** With `SERVER_LAN_IP` set, Poo talks to the server over plain HTTP at home, so `POO_KEY` and the audio could be read by anyone on your Wi-Fi; the same key is sent in the clear to port 7000 by `tools/poo_voice.py`. Leave `SERVER_LAN_IP` unset to always use HTTPS. Traffic over the internet is always HTTPS with certificate checks.
- Check the terms of the services you use, including their rules about children and minors, before you give Poo to a kid. You are responsible for how you use them.

## Repository layout

```
firmware/poo/       ESP32-S3 firmware (Arduino)
server/             Python server (aiohttp, Docker)
tools/              voice picker, factory reset
hardware/print/     STL / 3MF / STEP files
hardware/cad/       SolidCraft source of the case
docs/booklet/       assembly booklet (PDF) and its generator
docs/wiring/        animated wiring guide
```

## License

[MIT](LICENSE)
