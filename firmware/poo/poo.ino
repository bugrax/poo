// poo.ino — Poo: a voice assistant for kids, with a round touch screen as its face.
//
// Board: Waveshare ESP32-S3-Touch-LCD-1.28 (GC9A01 240x240 round display, CST816 touch)
// Wired: INMP441 microphone + MAX98357 amplifier + 4 ohm speaker (12-pin cable, see config.h)
//
// What it does:
//   - Plays a short tune at startup                           -> amp and speaker check
//   - Shows Poo's face, blinking now and then                 -> display check
//   - The green ring around the edge follows the sound level  -> microphone check
//   - Hold the screen: Poo listens and records (up to 6 s at 16 kHz).
//     Let go: the recording goes straight to Gemini Live (gemini-live-1) over wss:// and the
//     native 24 kHz spoken reply plays while it streams in, with the mouth moving. If Gemini
//     can't be reached Poo plays the recording back.
//   - Serial port at 115200: levels, touches, transcripts and errors
//   - Network (net.h): joins a known Wi-Fi network; if there is none it opens its own setup
//     network and shows a QR code on the screen. Five quick taps within 3 s open/close setup.
//   - TCP port 7000: "POO1 <POO_KEY>\n" (16 kHz PCM) or "POO1 <POO_KEY> 24000\n" (24 kHz PCM)
//     followed by raw PCM plays that audio; "POO1 <POO_KEY> RESET\n" is a factory reset.
//
// Build and upload:  ./flash.sh -m

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <math.h>
#include "config.h"
#include "lang.h"
#include "net.h"
#if POO_GEMINI_LIVE
#include "persona.h"
#include "gemini_live.h"
#endif

// ---------------------------------------------------------------- display
static Arduino_DataBus *bus = new Arduino_ESP32SPI(
    PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, GFX_NOT_DEFINED);
static Arduino_GFX *panel = new Arduino_GC9A01(bus, PIN_LCD_RST, 0, true);
// Frames are drawn into a buffer in PSRAM first and sent in one go: no flicker.
static Arduino_Canvas *gfx = new Arduino_Canvas(240, 240, panel);

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
static const uint16_t C_BG     = RGB(122, 74, 38);    // Poo brown
static const uint16_t C_EYE    = RGB(255, 255, 255);
static const uint16_t C_PUPIL  = RGB(25, 15, 10);
static const uint16_t C_MOUTH  = RGB(60, 25, 12);
static const uint16_t C_TONGUE = RGB(235, 110, 120);
static const uint16_t C_GREEN  = RGB(90, 220, 110);
#if POO_GEMINI_LIVE
static const uint16_t C_YELLOW = RGB(245, 195, 65);
#endif
static const uint16_t C_RED    = RGB(240, 60, 50);
static const uint16_t C_TEXT   = RGB(245, 225, 200);

// ---------------------------------------------------------------- audio
static I2SClass mic;   // INMP441, input only
static I2SClass amp;   // MAX98357, output only

enum State : uint8_t { ST_BOOT, ST_IDLE, ST_REC, ST_PLAY, ST_THINK };
static volatile State state = ST_BOOT;

static bool micOk = false, ampOk = false, touchOk = false;
static volatile float levelDb = -90.0f;   // RMS level of the last 16 ms, dBFS
static volatile float peakDb  = -90.0f;
static volatile float mouthLevel = 0.0f;  // 0..1, how wide the mouth opens while playing
static volatile bool  micSilent = false;  // raw data never changes (wire loose/swapped)
static volatile int   micCh = 0;          // 0 left, 1 right. Left when L/R is tied to GND
static volatile float chDb[2] = {-120, -120};   // diagnostics: 24-bit level of both channels
static volatile int32_t chMean[2] = {0, 0};
static volatile uint32_t rawL = 0, rawR = 0;

static const size_t REC_MAX = (size_t)MIC_SAMPLE_RATE * REC_MAX_SEC;
static int16_t *recBuf = nullptr;         // in PSRAM (16 kHz mono 16-bit)
static volatile size_t recLen = 0;          // samples stored in recBuf[0..recLen)
static volatile size_t recTotalSamples = 0; // total samples captured during the current press (monotonic)
#if POO_GEMINI_LIVE
static size_t recSent = 0;                  // Core 0 only: live-stream cursor into recBuf
static bool recWrapped = false;             // Core 0 only: true if speech exceeded REC_MAX (15 s) and wrapped
static bool liveInputActive = false;        // Core 0 only: true while streaming mic live to warm Gemini WS
static bool liveInputFailed = false;        // Core 0 only: true after a mid-turn send error (falls back to buffered)
static volatile bool interruptRequested = false; // Core 1 -> Core 0: touch pressed during playback/thinking
static volatile bool touchHeld = false;          // Core 1 -> Core 0: whether finger is currently held down
static const size_t LIVE_MIN_START_SAMPLES = (size_t)MIC_SAMPLE_RATE * 35 / 100; // 350 ms (> 300 ms tap threshold)
static const size_t LIVE_CHUNK_SAMPLES = 1536; // 96 ms = 3072 bytes -> exact 4096 base64 chars
#endif

static const int CHUNK = 256;             // 16 ms at 16 kHz (mic)
#if POO_GEMINI_LIVE
static const int AMP_CHUNK = 384;         // 16 ms at 24 kHz (amp)
#else
static const int AMP_CHUNK = 256;         // 16 ms at 16 kHz (amp)
#endif

// A short note with a soft start and end so the speaker doesn't click (24 kHz amp).
static void playTone(float freq, int ms, float vol) {
  static int16_t buf[AMP_CHUNK * 2];
  static float ph = 0;
  const int total = AMP_SAMPLE_RATE * ms / 1000;
  const int ramp = AMP_SAMPLE_RATE / 200; // 5 ms
  for (int i = 0; i < total; i += AMP_CHUNK) {
    for (int k = 0; k < AMP_CHUNK; k++) {
      int n = i + k;
      float env = 1.0f;
      if (n < ramp) env = (float)n / ramp;
      else if (n > total - ramp) env = fmaxf(0.0f, (float)(total - n) / ramp);
      float s = (n < total) ? sinf(ph) * vol * env * 32767.0f : 0.0f;
      ph += 2.0f * (float)M_PI * freq / AMP_SAMPLE_RATE;
      if (ph > 2.0f * (float)M_PI) ph -= 2.0f * (float)M_PI;
      buf[2 * k] = buf[2 * k + 1] = (int16_t)s;
      mouthLevel = env * 0.8f;
    }
    amp.write((uint8_t *)buf, sizeof(buf));
  }
  mouthLevel = 0;
}

static void playSilence(int ms) {
  static int16_t z[AMP_CHUNK * 2] = {0};
  for (int t = 0; t < ms; t += 16) amp.write((uint8_t *)z, sizeof(z));
}

// Read one chunk from the microphone, convert it to 16 bits, measure the level, record if needed.
static void micChunk() {
  static int32_t raw[CHUNK * 2];            // left, right, left, right...
  static float dcX = 0, dcY = 0;
  static int sameRun = 0;

  size_t got = mic.readBytes((char *)raw, sizeof(raw)) / 8;
  if (got == 0) return;

  // Diagnostics: raw level of both channels (relative to 24-bit full scale)
  for (int c = 0; c < 2; c++) {
    double m = 0, q = 0;
    for (size_t i = 0; i < got; i++) m += (raw[2 * i + c] >> 8);
    m /= got;
    for (size_t i = 0; i < got; i++) { double d = (raw[2 * i + c] >> 8) - m; q += d * d; }
    chDb[c] = 20.0f * log10f(sqrtf((float)(q / got)) / 8388608.0f + 1e-9f);
    chMean[c] = (int32_t)m;
  }
  rawL = (uint32_t)raw[0]; rawR = (uint32_t)raw[1];

  double acc = 0;
  int pk = 0;
  bool allSame = true;
  const int ch = micCh;
  for (size_t i = 0; i < got; i++) {
    int32_t r = raw[2 * i + ch];
    if (r != raw[ch]) allSame = false;
    float x = (float)(r >> MIC_SHIFT);
    float y = x - dcX + 0.995f * dcY;     // DC blocker (the INMP441 has an offset)
    dcX = x; dcY = y;
    int v = (int)y;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    acc += (double)v * v;
    if (abs(v) > pk) pk = abs(v);
    if (state == ST_REC) {
      recTotalSamples = recTotalSamples + 1;
      if (recLen < REC_MAX) { size_t n = recLen; recBuf[n] = (int16_t)v; recLen = n + 1; }
    }
  }
  float rms = sqrtf((float)(acc / got));
  levelDb = 20.0f * log10f(rms / 32768.0f + 1e-6f);
  peakDb = 20.0f * log10f(pk / 32768.0f + 1e-6f);

  // The same number over and over (0 or -1) means the microphone sends no data.
  sameRun = allSame ? sameRun + 1 : 0;
  micSilent = sameRun > 30;               // ~0.5 s

  // Only cap recording length in buffered fallback mode (cold WS / offline) or server mode.
#if POO_GEMINI_LIVE
  if (state == ST_REC && !liveInputActive && recLen >= REC_MAX) state = ST_PLAY;
#else
  if (state == ST_REC && recLen >= REC_MAX) state = ST_PLAY;
#endif
}

// Plays audio pushed over the network while it arrives. First comes the line:
//   "POO1 <key>\n"        -> raw PCM, 16 kHz, 16-bit, mono (upsampled to 24 kHz)
//   "POO1 <key> 24000\n"  -> raw PCM, 24 kHz, 16-bit, mono (native amp rate)
//   "POO1 <key> RESET\n"  -> factory reset
static void playStream(Client &c, const char *label, bool input24k);

static void handleAudioPort(WiFiClient &c) {
  char head[sizeof("POO1 " POO_KEY " 24000") + 8];
  size_t h = 0;
  uint32_t t0 = millis();
  while (h < sizeof(head) - 1 && millis() - t0 < 1500) {
    if (!c.available()) { vTaskDelay(1); continue; }
    char ch = c.read();
    if (ch == '\n') break;
    head[h++] = ch;
  }
  head[h] = 0;
  if (h && head[h - 1] == '\r') head[--h] = 0;
  if (strcmp(head, "POO1 " POO_KEY " RESET") == 0) {   // factory reset from the local network
    c.print("ok, resetting\n");
    c.stop();
    factoryReset();
  }
  bool input24k = false;
  if (strcmp(head, "POO1 " POO_KEY " 24000") == 0) {
    input24k = true;
  } else if (strcmp(head, "POO1 " POO_KEY) != 0) {
    Serial.printf("[audio-port] wrong key, closing (%s)\n", c.remoteIP().toString().c_str());
    c.stop();
    return;
  }
  Serial.printf("[audio-port] %s is sending %s audio\n",
                c.remoteIP().toString().c_str(), input24k ? "24 kHz" : "16 kHz");
  playStream(c, "audio-port", input24k);
}

#if POO_GEMINI_LIVE
// Audio from the network first fills this ring (PSRAM, 16 s at 24 kHz) and the speaker plays from it:
// Gemini Live emits replies in a burst faster than real time, so a 16 s ring absorbs an entire reply
// without stalling the WebSocket and makes playback immune to mid-reply Wi-Fi blips.
static const size_t RING_SIZE = 768000;     // 16 s (24 kHz, 16-bit, mono)
static const size_t START_FILL = 12000;     // start playing once 250 ms are buffered (less if the stream has ended)
#else
// Audio from the network first fills this ring (PSRAM, 2 s) and the speaker plays from it.
static const size_t RING_SIZE = 64000;      // 2 s (16 kHz, 16-bit, mono)
static const size_t START_FILL = 8000;      // start playing once 250 ms are buffered (less if the stream has ended)
#endif
static uint8_t *ring = nullptr;
static char lastPlay[112] = "";             // summary of the last playback

// Plays raw PCM (16-bit, mono) from the connection while it arrives; ends when the sender closes.
static void playStream(Client &c, const char *label, bool input24k) {
  static int16_t out[AMP_CHUNK * 2];
#if POO_GEMINI_LIVE
  static int16_t in16[CHUNK];
  static int16_t up24[AMP_CHUNK + 2];
  poo_gemini::Upsampler16to24 upsampler;
  upsampler.reset();
#else
  (void)input24k;
#endif

  state = ST_PLAY;
  size_t head = 0, filled = 0, total = 0, minFill = RING_SIZE;
  const size_t startNeed = input24k ? START_FILL : 8000;
  uint32_t t0 = millis(), last = t0, firstAudio = 0, lastWrite = 0, maxGap = 0, waited = 0, waitStart = 0;
  int gaps = 0;
  bool playing = false, ended = false;
  while (true) {
    // 1) take whatever the network has; at most 4 KB per round so the speaker isn't starved
    if (!ended) {
      size_t got = 0;
      while (got < 4096 && filled < RING_SIZE) {
        int av = c.available();
        if (av <= 0) break;
        size_t pos = (head + filled) % RING_SIZE;
        size_t n = min(min((size_t)av, (size_t)4096 - got), min(RING_SIZE - filled, RING_SIZE - pos));
        int r = c.read(ring + pos, n);
        if (r <= 0) break;
        filled += r; got += r; last = millis();
      }
      if (got == 0) {
        if (!c.connected() && c.available() <= 0) ended = true;
        else if (millis() - last > 3000) { Serial.printf("[%s] no data for 3 s, stopping\n", label); ended = true; }
      }
    }
    // 2) don't play before enough is buffered; if it runs dry, buffer again
    if (!playing) {
      if (filled >= startNeed || (ended && filled >= 2)) {
        playing = true;
        if (!firstAudio) firstAudio = millis();
        if (waitStart) { waited += millis() - waitStart; waitStart = 0; }
      } else if (ended) {
        break;
      } else {
        vTaskDelay(2);
        continue;
      }
    }
    // 3) play at most 16 ms from the ring
    size_t nOut = 0;
#if POO_GEMINI_LIVE
    const int16_t *playPtr = nullptr;
    if (input24k) {
      nOut = min(filled / 2, (size_t)AMP_CHUNK);
      if (nOut == 0) {
        if (ended) break;
        playing = false; gaps++; waitStart = millis(); lastWrite = 0;
        continue;
      }
      if (!ended) minFill = min(minFill, filled);
      for (size_t k = 0; k < nOut; k++) {
        size_t pos = (head + 2 * k) % RING_SIZE;
        up24[k] = (int16_t)((uint16_t)ring[pos] | ((uint16_t)ring[(pos + 1) % RING_SIZE] << 8));
      }
      head = (head + 2 * nOut) % RING_SIZE;
      filled -= 2 * nOut;
      playPtr = up24;
    } else {
      size_t nIn = min(filled / 2, (size_t)CHUNK);
      if (nIn == 0) {
        if (ended) {
          size_t tail = upsampler.flush(up24, AMP_CHUNK + 2);
          if (tail > 0) {
            for (size_t k = 0; k < tail; k++) {
              float s = up24[k] * NET_VOLUME;
              if (s > 32767) s = 32767;
              if (s < -32768) s = -32768;
              out[2 * k] = out[2 * k + 1] = (int16_t)s;
            }
            amp.write((uint8_t *)out, tail * 4);
            total += tail;
          }
          break;
        }
        playing = false; gaps++; waitStart = millis(); lastWrite = 0;
        continue;
      }
      if (!ended) minFill = min(minFill, filled);
      for (size_t k = 0; k < nIn; k++) {
        size_t pos = (head + 2 * k) % RING_SIZE;
        in16[k] = (int16_t)((uint16_t)ring[pos] | ((uint16_t)ring[(pos + 1) % RING_SIZE] << 8));
      }
      head = (head + 2 * nIn) % RING_SIZE;
      filled -= 2 * nIn;
      nOut = upsampler.process(in16, nIn, up24, AMP_CHUNK + 2);
      playPtr = up24;
    }

    double acc = 0;
    for (size_t k = 0; k < nOut; k++) {
      float s = playPtr[k] * NET_VOLUME;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
      acc += (double)s * s;
    }
#else
    nOut = min(filled / 2, (size_t)AMP_CHUNK);
    if (nOut == 0) {
      if (ended) break;
      playing = false; gaps++; waitStart = millis(); lastWrite = 0;
      continue;
    }
    if (!ended) minFill = min(minFill, filled);
    double acc = 0;
    for (size_t k = 0; k < nOut; k++) {
      size_t pos = (head + 2 * k) % RING_SIZE;
      int16_t smp = (int16_t)((uint16_t)ring[pos] | ((uint16_t)ring[(pos + 1) % RING_SIZE] << 8));
      float s = smp * NET_VOLUME;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
      acc += (double)s * s;
    }
    head = (head + 2 * nOut) % RING_SIZE;
    filled -= 2 * nOut;
#endif
    mouthLevel = fminf(1.0f, sqrtf((float)(acc / max((size_t)1, nOut))) / 32768.0f * 6.0f);
    uint32_t nowMs = millis();
    if (lastWrite) maxGap = max(maxGap, nowMs - lastWrite);
    amp.write((uint8_t *)out, nOut * 4);
    lastWrite = millis();
    total += nOut;
  }
  c.stop();
  playSilence(100);
  mouthLevel = 0;
  char minBuf[12] = "-";
  if (minFill != RING_SIZE) snprintf(minBuf, sizeof minBuf, "%ums", (unsigned)(minFill / (input24k ? 48 : 32)));
  snprintf(lastPlay, sizeof(lastPlay), "%s %.1fs gaps=%d waited=%lums minbuf=%s maxgap=%lums first=%lums",
           label, (float)total / AMP_SAMPLE_RATE, gaps, (unsigned long)waited, minBuf,
           (unsigned long)maxGap, (unsigned long)(firstAudio ? firstAudio - t0 : 0));
  Serial.printf("[%s] %s\n", label, lastPlay);
}

#if POO_GEMINI_LIVE
// Sends the recording directly to Gemini Live (gemini-live-1) and streams the reply while it arrives.
// Returns false if Gemini can't be reached so Poo falls back to playing the recording back.
static bool askGeminiLive() {
  if (!wifiUp) {
    Serial.println("[gemini] no wifi, playing the recording back myself");
    return false;
  }
  return geminiLiveTalk(
      recBuf, recLen,
      ring, RING_SIZE, START_FILL,
      NET_VOLUME, amp,
      []() { state = ST_THINK; },
      []() { state = ST_PLAY; },
      [](float m) { mouthLevel = m; },
      playSilence,
      []() { return (bool)interruptRequested; },
      lastPlay, sizeof(lastPlay));
}

// Plays the 16 kHz recording offline (upsampled to 24 kHz for the amp).
static void playRecording() {
  static int16_t up[AMP_CHUNK + 2];
  static int16_t out[(AMP_CHUNK + 2) * 2];
  poo_gemini::Upsampler16to24 upsampler;
  upsampler.reset();
  size_t n = recLen;
  int pk = 1;
  for (size_t i = 0; i < n; i++) pk = max(pk, abs((int)recBuf[i]));
  float g = fminf(MAX_PLAY_GAIN, 0.9f * 32767.0f / pk) * PLAY_VOLUME;
  Serial.printf("[play] %.1f s, recording peak %.1f dBFS, gain x%.2f\n",
                (float)n / MIC_SAMPLE_RATE, 20.0f * log10f(pk / 32768.0f), g);

  for (size_t i = 0; i < n; i += CHUNK) {
    if (interruptRequested) break;
    size_t nIn = min((size_t)CHUNK, n - i);
    size_t nOut = upsampler.process(recBuf + i, nIn, up, AMP_CHUNK + 2);
    double acc = 0;
    for (size_t k = 0; k < nOut; k++) {
      float s = up[k] * g;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
      acc += (double)s * s;
    }
    float rms = sqrtf((float)(acc / max((size_t)1, nOut))) / 32768.0f;
    mouthLevel = fminf(1.0f, rms * 6.0f);
    amp.write((uint8_t *)out, nOut * 4);
  }
  size_t tail = upsampler.flush(up, AMP_CHUNK + 2);
  if (tail > 0) {
    for (size_t k = 0; k < tail; k++) {
      float s = up[k] * g;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
    }
    amp.write((uint8_t *)out, tail * 4);
  }
  playSilence(100);
  mouthLevel = 0;
}
#else
// Sends the recording to the Poo server and plays the spoken reply while it arrives.
// Returns false if the server can't be reached.
static bool askServer() {
  const char *host = "", *prefix = "";
  Client *cp = connectServer(&host, &prefix);
  if (!cp) {
    Serial.println("[server] can't connect, playing the recording back myself");
    return false;
  }
  Client &c = *cp;
  const size_t bytes = recLen * 2;
  c.printf("POST %s/talk HTTP/1.0\r\nHost: %s\r\nX-Poo-Key: %s\r\nX-Poo-Last-Play: %s\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\n\r\n",
           prefix, host, POO_KEY, lastPlay[0] ? lastPlay : "-", (unsigned)bytes);
  const uint8_t *p = (const uint8_t *)recBuf;
  for (size_t sent = 0; sent < bytes;) {
    size_t n = c.write(p + sent, min((size_t)4096, bytes - sent));
    if (n == 0) { Serial.println("[server] send failed"); c.stop(); return false; }
    sent += n;
  }
  state = ST_THINK;
  uint32_t t0 = millis();
  int code = 0;
  bool headersDone = false;
  while (!headersDone && millis() - t0 < 25000) {
    if (!c.available()) {
      if (!c.connected()) break;
      vTaskDelay(5);
      continue;
    }
    String line = c.readStringUntil('\n');
    line.trim();
    if (code == 0 && line.startsWith("HTTP/")) code = line.substring(9, 12).toInt();
    else if (line.startsWith("X-Poo-Heard:") || line.startsWith("X-Poo-Reply:")) Serial.printf("[server] %s\n", line.c_str());
    else if (line.length() == 0) headersDone = true;
  }
  Serial.printf("[server] reply %d, first byte after %lu ms\n", code, (unsigned long)(millis() - t0));
  if (code != 200 || !headersDone) { c.stop(); return false; }
  playStream(c, "server", false);
  return true;
}

// Plays the recording. Quiet recordings are boosted by at most MAX_PLAY_GAIN.
static void playRecording() {
  static int16_t out[CHUNK * 2];
  size_t n = recLen;
  int pk = 1;
  for (size_t i = 0; i < n; i++) pk = max(pk, abs((int)recBuf[i]));
  float g = fminf(MAX_PLAY_GAIN, 0.9f * 32767.0f / pk) * PLAY_VOLUME;
  Serial.printf("[play] %.1f s, recording peak %.1f dBFS, gain x%.2f\n",
                (float)n / SAMPLE_RATE, 20.0f * log10f(pk / 32768.0f), g);

  for (size_t i = 0; i < n; i += CHUNK) {
    double acc = 0;
    for (int k = 0; k < CHUNK; k++) {
      float s = (i + k < n) ? recBuf[i + k] * g : 0.0f;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
      acc += (double)s * s;
    }
    float rms = sqrtf((float)(acc / CHUNK)) / 32768.0f;
    mouthLevel = fminf(1.0f, rms * 6.0f);
    amp.write((uint8_t *)out, sizeof(out));
  }
  playSilence(100);
  mouthLevel = 0;
}
#endif

// Short sounds for network events:
//   1  connected (rising)
//  -1  failed (falling)
//  -2  Gemini unreachable / fallback chirp (short 2-note descending)
//   2  setup opened (ding-dong)
static void playEffect(int8_t kind) {
  const float v = 0.22f * PLAY_VOLUME / 0.30f;
  if (kind == 1) {
    const float n[] = {659.25f, 783.99f, 1046.5f, 1318.5f};
    for (float f : n) playTone(f, 90, v);
  } else if (kind == -1) {
    const float n[] = {392.0f, 329.63f, 261.63f};
    for (float f : n) playTone(f, 180, v);
  } else if (kind == -2) {
    playTone(440.0f, 90, v);
    playSilence(30);
    playTone(330.0f, 120, v);
  } else {
    playTone(880.0f, 120, v);
    playSilence(60);
    playTone(659.25f, 160, v);
  }
  playSilence(100);
}

static void audioTask(void *) {
  // Startup tune: Poo says "hello"
  if (ampOk) {
    const float notes[] = {523.25f, 659.25f, 783.99f, 1046.5f};
    for (float f : notes) playTone(f, 110, 0.25f * PLAY_VOLUME / 0.30f);
    playSilence(150);
  }
  // Which channel is the microphone on? In silence the real mic is quiet, an unused line is noisy.
  if (micOk) {
    float s0 = 0, s1 = 0;
    for (int i = 0; i < 4; i++) micChunk();           // drop stale data
    for (int i = 0; i < 30; i++) { micChunk(); s0 += chDb[0]; s1 += chDb[1]; }
    s0 /= 30; s1 /= 30;
    Serial.printf("[mic] in silence: left %.1f dBFS, right %.1f dBFS\n", s0, s1);
    // With L/R on GND the audio comes on the left and the right channel stays empty (all 0). Only
    // switch away from left when left is noisy (an unused line) and right really carries something.
    if (s0 > -30 && s1 > -100 && s1 < s0 - 15) {
      micCh = 1;
      Serial.println("[mic] audio is on the RIGHT channel: L/R pin doesn't seem to be tied to GND. Using the right channel, but check L/R.");
    } else if (s0 < -100) {
      Serial.println("[mic] left channel is empty too: check the SD wire and 3.3 V.");
    } else if (s0 > -30) {
      Serial.println("[mic] both channels are noisy: check the SD/SCK/WS wires and 3.3 V.");
    }
  }
  state = ST_IDLE;
#if POO_GEMINI_LIVE
  Serial.println("[audio] ready. Hold the screen and talk: on release Poo talks directly to Gemini Live.");
  uint32_t lastGeminiPoll = 0;
#else
  Serial.println("[audio] ready. Hold the screen and talk: on release Poo asks the server and plays the answer.");
#endif
  for (;;) {
    if (state == ST_IDLE && soundRequest) {
      int8_t kind = soundRequest;
      soundRequest = 0;
      if (ampOk) playEffect(kind);
      for (int i = 0; i < 8 && micOk; i++) micChunk();
      continue;
    }
#if POO_GEMINI_LIVE
    if (state == ST_IDLE && geminiWarmupRequest) {
      geminiWarmupRequest = false;
      if (wifiUp) geminiLiveConnect();
      continue;
    }
    if (state == ST_IDLE && wifiUp && geminiReconnectRequest) {
      geminiReconnectRequest = false;
      geminiLiveClose(true); // clear resume handle so new voice/lang/key take effect
      geminiLiveConnect();
      continue;
    }
    if (state == ST_IDLE && millis() - lastGeminiPoll >= 250) {
      lastGeminiPoll = millis();
      geminiLivePoll(lastGeminiPoll, wifiUp);
    }
    if (state == ST_IDLE) {
      if (liveInputActive) {
        // Guard against an orphaned activityStart if Core 1 cancelled back to ST_IDLE
        geminiLiveClose(false);
        Serial.println("[gemini] cancelled orphaned live turn");
      }
      liveInputActive = false;
      liveInputFailed = false;
      recSent = 0;
      recWrapped = false;
    }
    if (state == ST_REC && micOk) {
      micChunk();
      if (!liveInputActive && !liveInputFailed && recTotalSamples >= LIVE_MIN_START_SAMPLES &&
          wifiUp && geminiLiveIsWarm()) {
        size_t n = recLen;
        if (geminiLiveBeginInput() && geminiLiveSendInput(recBuf, n)) {
          liveInputActive = true;
          recSent = n; // keep full recBuf[0..recLen) for retry/fallback up to 15 s
          Serial.println("[gemini] live mic streaming started");
        } else {
          liveInputFailed = true;
          geminiLiveClose(false);
          Serial.println("[gemini] live start failed, buffering for fallback");
        }
      } else if (liveInputActive) {
        size_t avail = recLen - recSent;
        if (avail >= LIVE_CHUNK_SAMPLES) {
          if (geminiLiveSendInput(recBuf + recSent, avail)) {
            recSent += avail;
            // Wrap only past 15 s so live streaming stays unlimited while preserving retry buffer <= 15 s
            if (recLen + LIVE_CHUNK_SAMPLES >= REC_MAX) {
              recLen = 0;
              recSent = 0;
              recWrapped = true;
            }
          } else {
            liveInputActive = false;
            liveInputFailed = true;
            geminiLiveClose(false);
            Serial.println("[gemini] live stream dropped, buffering remainder");
          }
        }
        if (liveInputActive) geminiLiveDrainWhileRecording();
      }
    } else if (state == ST_PLAY) {
      if (ampOk) {
        bool ok = false;
        if (liveInputActive) {
          size_t tailStart = recSent;
          size_t tailLen = (recLen > tailStart) ? (recLen - tailStart) : 0;
          ok = geminiLiveFinishInput(
              recBuf + tailStart, tailLen,
              ring, RING_SIZE, START_FILL,
              NET_VOLUME, amp,
              []() { state = ST_THINK; },
              []() { state = ST_PLAY; },
              [](float m) { mouthLevel = m; },
              playSilence,
              []() { return (bool)interruptRequested; },
              lastPlay, sizeof(lastPlay));
          liveInputActive = false;
          liveInputFailed = false;
          // If live turn failed and full audio is still in recBuf (<= 15 s), retry buffered once!
          if (!ok && !interruptRequested && !recWrapped && recLen > 0) {
            Serial.println("[gemini] live turn failed, retrying buffered once");
            ok = askGeminiLive();
          }
          if (!ok && !interruptRequested && recLen > 0) {
            playEffect(-2);
            playRecording();
          }
        } else {
          ok = askGeminiLive();
          liveInputFailed = false;
          if (!ok && !interruptRequested) {
            playEffect(-2);
            playRecording();
          }
        }
      }
      // Drop the microphone data that piled up while playing
      for (int i = 0; i < 8 && micOk; i++) micChunk();
      recLen = 0;
      recTotalSamples = 0;
      recSent = 0;
      recWrapped = false;
      if (interruptRequested) {
        interruptRequested = false;
        state = touchHeld ? ST_REC : ST_IDLE; // seamless barge-in if finger is still held
      } else {
        state = ST_IDLE;
      }
    } else if (audioPortOpen && state == ST_IDLE && ampOk) {
#else
    if (state == ST_IDLE && selfTestRequest) {
      selfTestRequest = false;
      internetSelfTest();
      continue;
    }
    if (state == ST_PLAY) {
      if (ampOk && !askServer()) playRecording();
      // Drop the microphone data that piled up while playing
      for (int i = 0; i < 8 && micOk; i++) micChunk();
      recLen = 0;
      recTotalSamples = 0;
      state = ST_IDLE;
    } else if (audioPortOpen && state == ST_IDLE && ampOk) {
#endif
      WiFiClient c = audioPort.accept();
      if (c) {
        handleAudioPort(c);
        for (int i = 0; i < 8 && micOk; i++) micChunk();
        state = ST_IDLE;
      } else if (micOk) {
        micChunk();
      } else {
        vTaskDelay(pdMS_TO_TICKS(20));
      }
    } else if (micOk) {
      micChunk();
    } else {
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
}

// ---------------------------------------------------------------- touch
// CST816 touch controller over I2C.
static bool tpRepeatedStart = true;

static bool tpRead(uint8_t reg, uint8_t *buf, size_t len) {
  Wire.beginTransmission(TOUCH_I2C_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(!tpRepeatedStart) != 0) return false;
  if (Wire.requestFrom((int)TOUCH_I2C_ADDR, (int)len) != (int)len) return false;
  for (size_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

static void i2cScan() {
  Serial.print("[i2c] devices found:");
  bool any = false;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { Serial.printf(" 0x%02X", a); any = true; }
  }
  Serial.println(any ? "" : " (none)");
}

static bool touchBegin(bool quiet = false) {
  uint8_t id = 0;
  for (int attempt = 0; attempt < 6; attempt++) {
    tpRepeatedStart = (attempt % 2 == 0);
    if (tpRead(0xA7, &id, 1)) {
      Wire.beginTransmission(TOUCH_I2C_ADDR);   // turn auto-sleep off
      Wire.write(0xFE);
      Wire.write(0x01);
      Wire.endTransmission();
      Serial.printf("[touch] CST816 found, id=0x%02X\n", id);
      return true;
    }
    delay(50);
  }
  if (!quiet) Serial.println("[touch] CST816 not answering (may be asleep): touch the screen once");
  return false;
}

static bool touchDown() {
  uint8_t d[7];
  if (!tpRead(0x00, d, 7)) return false;
  return (d[2] & 0x0F) > 0;
}

// ---------------------------------------------------------------- face
static void centerText(const char *s, int y, uint16_t color, int size = 2) {
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  int w = strlen(s) * 6 * size;
  gfx->setCursor(120 - w / 2, y);
  gfx->print(s);
}

// Wi-Fi setup screen: QR code to scan with a phone, network name and password
static void drawSetupScreen(uint32_t now) {
  gfx->fillScreen(C_BG);
  if (qrN) {
    const int m = 4, q = qrN * m, x0 = 120 - q / 2, y0 = 92 - q / 2;
    gfx->fillRoundRect(x0 - 8, y0 - 8, q + 16, q + 16, 6, C_EYE);
    for (int y = 0; y < qrN; y++)
      for (int x = 0; x < qrN; x++)
        if (qrBit[y][x]) gfx->fillRect(x0 + x * m, y0 + y * m, m, m, C_PUPIL);
  }
  centerText(TXT_SCAN_QR, 164, C_TEXT, 1);
  centerText(TXT_NETWORK_LABEL SETUP_AP_NAME, 177, C_TEXT, 1);
  centerText(TXT_PASSWORD_LABEL SETUP_PASS, 190, C_TEXT, 1);
  if (setupText[0]) centerText(setupText, 206, (now / 500) % 2 ? C_GREEN : C_TEXT, 1);
  gfx->flush();
}

static void drawFace(uint32_t now) {
  if (netMode == NET_SETUP && state != ST_REC && state != ST_PLAY) { drawSetupScreen(now); return; }
  static uint32_t nextBlink = 3000, blinkStart = 0;
  if (now >= nextBlink) { blinkStart = now; nextBlink = now + 2500 + random(2500); }
  float blink = 1.0f;
  uint32_t bt = now - blinkStart;
  if (bt < 180) blink = fabsf((float)bt - 90.0f) / 90.0f;   // closes and opens
  if (blink < 0.08f) blink = 0.08f;

  State st = state;
  gfx->fillScreen(C_BG);

  // Edge ring: red while listening, green with the mic level while idle
  float lv = (levelDb + 70.0f) / 50.0f;                    // -70..-20 dBFS -> 0..1
  lv = fminf(1.0f, fmaxf(0.0f, lv));
  if (st == ST_REC) {
    int w = 6 + (int)(lv * 10);
    gfx->fillArc(120, 120, 119, 119 - w, 0, 360, C_RED);
  } else if (st == ST_THINK) {                            // spinning arc: thinking
    int a = (now / 4) % 360;
    gfx->fillArc(120, 120, 119, 112, a, a + 70, C_GREEN);
  } else if (st == ST_IDLE && micOk && !micSilent) {
    int w = 2 + (int)(lv * 12);
    gfx->fillArc(120, 120, 119, 119 - w, 0, 360, C_GREEN);
  }

  // Eyes: wide open while recording, slightly narrowed while playing
  int ery = (st == ST_REC) ? 34 : (st == ST_PLAY ? 24 : 30);
  int erx = (st == ST_REC) ? 27 : 24;
  int ry = max(2, (int)(ery * blink));
  float t = now / 1000.0f;
  int gx = (st == ST_IDLE) ? (int)(6 * sinf(t * 0.7f)) : (st == ST_THINK ? 9 : 0);
  int gy = (st == ST_REC || st == ST_THINK) ? -8 : (int)(3 * sinf(t * 0.45f));
  for (int side = -1; side <= 1; side += 2) {
    int ex = 120 + side * 40, ey = 95;
    gfx->fillEllipse(ex, ey, erx, ry, C_EYE);
    if (ry > 8) {
      int pr = (st == ST_REC) ? 13 : 11;
      gfx->fillCircle(ex + gx, ey + gy, pr, C_PUPIL);
      gfx->fillCircle(ex + gx - 4, ey + gy - 5, 3, C_EYE);   // highlight
    }
  }

  // Mouth
  if (st == ST_PLAY || st == ST_BOOT) {
    int open = 5 + (int)(mouthLevel * 26);
    gfx->fillEllipse(120, 160, 36, open, C_MOUTH);
    if (open > 12) gfx->fillEllipse(120, 160 + open - 7, 18, 6, C_TONGUE);
  } else if (st == ST_REC) {
    gfx->fillCircle(120, 162, 12, C_MOUTH);                   // "o" mouth
  } else if (st == ST_THINK) {
    gfx->fillRoundRect(100, 158, 40, 8, 4, C_MOUTH);         // thoughtful flat mouth
  } else {
    gfx->fillArc(120, 128, 48, 40, 25, 155, C_MOUTH);          // smile
  }

  // Status line, connection dot, and errors
  if (!micOk || micSilent) centerText(TXT_NO_MIC, 40, C_RED);
  if (!ampOk) centerText(TXT_AMP_ERROR, 22, C_RED);
  if (!touchOk) centerText(TXT_NO_TOUCH, 58, C_RED, 1);
#if POO_GEMINI_LIVE
  if (ampOk) {
    // Subtle top dot: green = Gemini warm, amber = Wi-Fi up (idle/reconnecting), red = offline
    uint16_t dot = !wifiUp ? C_RED : (geminiWarmUi ? C_GREEN : C_YELLOW);
    gfx->fillCircle(120, 18, 4, dot);
  }
#endif
  centerText(netText, 214, wifiUp ? C_TEXT : C_RED, 1);
  if (st == ST_IDLE) centerText(TXT_HOLD_TO_TALK, 200, C_TEXT, 1);
  else if (st == ST_THINK) {
    char b[24];
    snprintf(b, sizeof b, "%s%.*s", TXT_THINKING, (int)((now / 400) % 4), "...");
    centerText(b, 200, C_TEXT, 1);
  } else if (st == ST_REC) {
    char b[24];
    snprintf(b, sizeof b, TXT_LISTENING, (float)recTotalSamples / MIC_SAMPLE_RATE);
    centerText(b, 200, C_TEXT, 1);
  }

  gfx->flush();
}

// ---------------------------------------------------------------- setup
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== Poo ===");
  Serial.printf("PSRAM: %lu bytes, %lu free\n", (unsigned long)ESP.getPsramSize(), (unsigned long)ESP.getFreePsram());

  ledcAttach(PIN_LCD_BL, 5000, 8);
  ledcWrite(PIN_LCD_BL, 0);
  if (!gfx->begin(40000000)) Serial.println("[display] FAILED TO START");
  gfx->fillScreen(C_BG);
  gfx->flush();
  ledcWrite(PIN_LCD_BL, 200);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  i2cScan();
  touchOk = touchBegin();

  recBuf = (int16_t *)ps_malloc(REC_MAX * sizeof(int16_t));
  if (!recBuf) Serial.println("[audio] could not allocate the recording buffer");
  ring = (uint8_t *)ps_malloc(RING_SIZE);
  if (!ring) Serial.println("[audio] could not allocate the playback buffer");
#if POO_GEMINI_LIVE
  geminiLiveInit();
#endif

  mic.setPins(PIN_MIC_SCK, PIN_MIC_WS, -1, PIN_MIC_SD);
  micOk = mic.begin(I2S_MODE_STD, MIC_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT,
                    I2S_SLOT_MODE_STEREO) && recBuf;          // both channels: we check at startup which one carries audio
  Serial.printf("[mic] I2S %s (%d Hz, SCK=%d WS=%d SD=%d)\n", micOk ? "on" : "FAILED",
                MIC_SAMPLE_RATE, PIN_MIC_SCK, PIN_MIC_WS, PIN_MIC_SD);

  amp.setPins(PIN_AMP_BCLK, PIN_AMP_LRC, PIN_AMP_DIN);
  ampOk = amp.begin(I2S_MODE_STD, AMP_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO) && ring;
  Serial.printf("[amp] I2S %s (%d Hz, BCLK=%d LRC=%d DIN=%d)\n", ampOk ? "on" : "FAILED",
                AMP_SAMPLE_RATE, PIN_AMP_BCLK, PIN_AMP_LRC, PIN_AMP_DIN);

#if POO_GEMINI_LIVE
  xTaskCreatePinnedToCore(audioTask, "audio", 12288, nullptr, 5, nullptr, 0);
#else
  xTaskCreatePinnedToCore(audioTask, "audio", 8192, nullptr, 5, nullptr, 0);
#endif
  netBegin();
}

void loop() {
  static uint32_t lastTouch = 0, lastLog = 0, lastFrame = 0;
  static bool wasDown = false;
  uint32_t now = millis();

  netLoop(now);

  static uint32_t lastProbe = 0;
  if (!touchOk && now - lastProbe >= 1000) {   // the controller wakes up on touch; we find it then
    lastProbe = now;
    touchOk = touchBegin(true);
  }

  if (touchOk && now - lastTouch >= 20) {
    lastTouch = now;
    bool down = touchDown();
#if POO_GEMINI_LIVE
    touchHeld = down;
#endif
    if (down && !wasDown && state == ST_IDLE) {
      recLen = 0;
      recTotalSamples = 0;
      state = ST_REC;
      Serial.println("[touch] pressed -> listening");
#if POO_GEMINI_LIVE
    } else if (down && !wasDown && (state == ST_PLAY || state == ST_THINK)) {
      interruptRequested = true;
      Serial.println("[touch] pressed -> interrupting playback");
#endif
    } else if (!down && wasDown && state == ST_REC) {
      if (recTotalSamples > MIC_SAMPLE_RATE * 3 / 10) {
        state = ST_PLAY;
        Serial.printf("[touch] released -> sending %.1f s\n", (float)recTotalSamples / MIC_SAMPLE_RATE);
      } else {
        recLen = 0;
        recTotalSamples = 0;
        state = ST_IDLE;
        // 5 quick taps within 3 s: open/close Wi-Fi setup
        static uint32_t firstTap = 0;
        static int tapCount = 0;
        if (now - firstTap > 3000) { tapCount = 0; firstTap = now; }
        if (++tapCount >= 5) {
          tapCount = 0;
          setupToggleRequest = true;
          Serial.println("[touch] 5 quick taps -> wifi setup");
        } else {
          Serial.println("[touch] too short, ignoring");
        }
      }
    }
    wasDown = down;
  }

  if (now - lastLog >= 500) {
    lastLog = now;
    if (state == ST_IDLE || state == ST_REC) {
      Serial.printf("[mic] level %6.1f dBFS  peak %6.1f dBFS%s | left %6.1f right %6.1f (raw %08lX %08lX) channel %s\n",
                    (float)levelDb, (float)peakDb, micSilent ? "  << NO DATA" : "",
                    (float)chDb[0], (float)chDb[1], (unsigned long)rawL, (unsigned long)rawR, micCh ? "right" : "left");
    }
  }

  if (now - lastFrame >= 33) {   // ~30 frames/s
    lastFrame = now;
    drawFace(now);
  }
  delay(2);
}
