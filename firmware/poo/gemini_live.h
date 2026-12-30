// gemini_live.h — direct ESP32-S3 WebSocket client for Gemini Live (BidiGenerateContent).
//
// Runs exclusively from Core 0 (audioTask) so mbedTLS is never accessed concurrently.
// Keeps a warm TLS + WebSocket session open for low-latency push-to-talk turns, handles
// sessionResumptionUpdate / GoAway / PING-PONG, and resets conversation memory after
// GEMINI_MEMORY_MINUTES of inactivity.
//
// SECURITY: GEMINI_API_KEY and the WebSocket path containing ?key=... are never logged.
#pragma once

#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <esp_random.h>
#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include "config.h"
#include "certs.h"
#include "persona.h"
#include "gemini_proto.h"

#ifndef GEMINI_LANG_CODE
#define GEMINI_LANG_CODE GEMINI_DEFAULT_LANG_CODE
#endif

static NetworkClientSecure gTls;
static bool gWsConnected = false;
static volatile bool geminiWarmUi = false;
static uint32_t gLastActivityMs = 0;
static uint32_t gLastPingMs = 0;
static uint32_t gPingSentMs = 0;
static bool gPingWaiting = false;
static bool gGoAwayPending = false;
static char gResumeHandle[256] = {0};

// Shared scratch buffer allocated in PSRAM (saves ~7.4 KB of internal SRAM BSS).
static constexpr size_t GEMINI_SCRATCH_CAP = 4352;
static char *gScratch = nullptr;

static poo_gemini::WsFrameReader gWsReader;
static poo_gemini::GeminiFrameParser gParser;

static bool geminiLiveInit() {
  if (gScratch) return true;
  gScratch = (char *)ps_malloc(GEMINI_SCRATCH_CAP);
  if (!gScratch) gScratch = (char *)malloc(GEMINI_SCRATCH_CAP);
  if (!gScratch) {
    Serial.println("[gemini] could not allocate scratch buffer");
    return false;
  }
  return true;
}

static void geminiRandMask(uint8_t out[4]) {
  uint32_t r = esp_random();
  out[0] = (uint8_t)(r & 0xFF);
  out[1] = (uint8_t)((r >> 8) & 0xFF);
  out[2] = (uint8_t)((r >> 16) & 0xFF);
  out[3] = (uint8_t)((r >> 24) & 0xFF);
}

static bool geminiWriteAll(const uint8_t *buf, size_t len) {
  size_t sent = 0;
  uint32_t t0 = millis();
  while (sent < len) {
    if (!gTls.connected()) return false;
    size_t n = gTls.write(buf + sent, len - sent);
    if (n == 0) {
      if (millis() - t0 > 3000) return false;
      vTaskDelay(1);
      continue;
    }
    sent += n;
  }
  return true;
}

static bool geminiSendFrame(uint8_t opcode, const uint8_t *payload, size_t len) {
  if (!gTls.connected()) return false;
  uint8_t mask[4];
  geminiRandMask(mask);
  uint8_t hdr[14];
  size_t hlen = poo_gemini::wsEncodeHeader(hdr, opcode, len, mask);
  if (!geminiWriteAll(hdr, hlen)) return false;

  uint8_t chunk[512];
  size_t off = 0;
  while (off < len) {
    size_t n = std::min(sizeof(chunk), len - off);
    memcpy(chunk, payload + off, n);
    poo_gemini::wsMask(chunk, n, mask, off);
    if (!geminiWriteAll(chunk, n)) return false;
    off += n;
  }
  return true;
}

static bool geminiSendText(const char *json, size_t len) {
  return geminiSendFrame(poo_gemini::WS_OP_TEXT, (const uint8_t *)json, len);
}

static void geminiLiveClose(bool clearHistory = false) {
  if (gWsConnected && gTls.connected()) {
    uint8_t closeCode[2] = {0x03, 0xE8}; // 1000 normal closure
    geminiSendFrame(poo_gemini::WS_OP_CLOSE, closeCode, 2);
  }
  gTls.stop();
  gWsConnected = false;
  geminiWarmUi = false;
  gGoAwayPending = false;
  gPingWaiting = false;
  gWsReader.reset();
  if (clearHistory) {
    gResumeHandle[0] = '\0';
  }
}

static void geminiUpdateResumption() {
  if (gParser.hasResumption) {
    if (gParser.resumable && gParser.newHandle[0]) {
      strncpy(gResumeHandle, gParser.newHandle, sizeof(gResumeHandle) - 1);
      gResumeHandle[sizeof(gResumeHandle) - 1] = '\0';
    }
    gParser.hasResumption = false;
  }
  if (gParser.goAway) {
    gGoAwayPending = true;
    gParser.goAway = false;
    Serial.println("[gemini] server requested reconnect (GoAway)");
  }
}

static void geminiHandleCtrl(uint8_t opcode, const uint8_t *data, size_t len, void *) {
  if (opcode == poo_gemini::WS_OP_PING) {
    geminiSendFrame(poo_gemini::WS_OP_PONG, data, len);
  } else if (opcode == poo_gemini::WS_OP_PONG) {
    gPingWaiting = false;
  } else if (opcode == poo_gemini::WS_OP_CLOSE) {
    uint16_t code = (len >= 2) ? (uint16_t)((data[0] << 8) | data[1]) : 0;
    char reason[64] = {0};
    if (len > 2) {
      size_t rl = std::min(sizeof(reason) - 1, len - 2);
      memcpy(reason, data + 2, rl);
    }
    Serial.printf("[gemini] server closed ws (code=%u %s)\n", (unsigned)code, reason);
    gWsConnected = false;
  }
}

static void geminiSetupDataCb(const uint8_t *data, size_t len, bool isEnd, void *) {
  gParser.feed(data, len, isEnd, nullptr, nullptr);
  if (isEnd) geminiUpdateResumption();
}

static bool geminiReadHttp101(uint32_t timeoutMs) {
  char line[256];
  size_t lineLen = 0;
  int status = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    int av = gTls.available();
    if (av <= 0) {
      if (!gTls.connected()) return false;
      vTaskDelay(2);
      continue;
    }
    int c = gTls.read();
    if (c < 0) continue;
    if (c == '\r') continue;
    if (c == '\n') {
      line[lineLen] = '\0';
      if (status == 0 && strncmp(line, "HTTP/", 5) == 0) {
        const char *sp = strchr(line, ' ');
        if (sp) status = atoi(sp + 1);
      } else if (lineLen == 0) {
        if (status != 101) {
          Serial.printf("[gemini] WebSocket upgrade failed (HTTP %d)\n", status);
          return false;
        }
        return true;
      }
      lineLen = 0;
    } else if (lineLen + 1 < sizeof(line)) {
      line[lineLen++] = (char)c;
    }
  }
  Serial.printf("[gemini] WebSocket upgrade timed out (HTTP %d)\n", status);
  return false;
}

static bool geminiConnectOnce(bool useResumeHandle) {
  if (!cfgGeminiKey[0]) {
    Serial.println("[gemini] GEMINI_API_KEY is empty");
    return false;
  }
  if (!geminiLiveInit()) return false;
  geminiLiveClose(false);
  gTls.setCACert(GOOGLE_ROOTS);
  gTls.setHandshakeTimeout(12);
  uint32_t t0 = millis();
  if (!gTls.connect(GEMINI_HOST, GEMINI_PORT, 8000)) {
    char err[96] = {0};
    gTls.lastError(err, sizeof(err));
    Serial.printf("[gemini] TLS connect failed: %s\n", err);
    return false;
  }
  gTls.setNoDelay(true);

  uint8_t keyRaw[16];
  for (int i = 0; i < 4; i++) {
    uint32_t r = esp_random();
    memcpy(keyRaw + i * 4, &r, 4);
  }
  char wsKey[32];
  poo_gemini::b64Encode(keyRaw, sizeof(keyRaw), wsKey, sizeof(wsKey));

  // Send HTTP/1.1 WebSocket Upgrade (never log the path because it contains GEMINI_API_KEY)
  gTls.printf("GET /ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key=%s HTTP/1.1\r\n"
              "Host: %s\r\n"
              "Upgrade: websocket\r\n"
              "Connection: Upgrade\r\n"
              "Sec-WebSocket-Key: %s\r\n"
              "Sec-WebSocket-Version: 13\r\n\r\n",
              cfgGeminiKey, GEMINI_HOST, wsKey);

  // Deadline-bounded, zero-heap HTTP 101 check
  if (!geminiReadHttp101(8000)) {
    gTls.stop();
    return false;
  }

  // Send initial BidiGenerateContentSetup using shared PSRAM scratch buffer
  size_t setupLen = poo_gemini::buildSetupJson(
      gScratch, GEMINI_SCRATCH_CAP,
      cfgGeminiModel, cfgGeminiVoice, cfgGeminiLang, POO_PERSONA,
      useResumeHandle ? gResumeHandle : nullptr);
  if (setupLen == 0) {
    Serial.println("[gemini] setup JSON overflow");
    gTls.stop();
    return false;
  }

  gWsReader.reset();
  gParser.resetAll();
  gWsConnected = true;
  if (!geminiSendText(gScratch, setupLen)) {
    Serial.println("[gemini] failed to send setup frame");
    geminiLiveClose(false);
    return false;
  }

  // Wait for setupComplete
  uint32_t ts = millis();
  uint8_t rxBuf[512];
  while (gWsConnected && !gParser.setupComplete && millis() - ts < 10000) {
    int av = gTls.available();
    if (av > 0) {
      int n = gTls.read(rxBuf, std::min((size_t)av, sizeof(rxBuf)));
      if (n > 0) {
        gWsReader.feed(rxBuf, (size_t)n, geminiSetupDataCb, geminiHandleCtrl, nullptr);
        if (gWsReader.hasError()) {
          Serial.println("[gemini] WS frame error during setup");
          break;
        }
      }
    } else if (!gTls.connected()) {
      break;
    } else {
      vTaskDelay(2);
    }
  }

  if (!gWsConnected || !gParser.setupComplete) {
    Serial.println("[gemini] setupComplete not received");
    geminiLiveClose(false);
    return false;
  }

  gLastActivityMs = millis();
  gLastPingMs = gLastActivityMs;
  gPingWaiting = false;
  gGoAwayPending = false;
  geminiWarmUi = true;
  Serial.printf("[gemini] connected (%s, voice=%s, lang=%s%s, %lu ms)\n",
                cfgGeminiModel, cfgGeminiVoice,
                cfgGeminiLang[0] ? cfgGeminiLang : "auto",
                (useResumeHandle && gResumeHandle[0]) ? ", resumed" : "",
                (unsigned long)(millis() - t0));
  return true;
}

static bool geminiLiveConnect() {
  if (gWsConnected && gTls.connected() && !gGoAwayPending) return true;
  bool tryResume = gResumeHandle[0] != '\0';
  if (geminiConnectOnce(tryResume)) return true;
  if (tryResume) {
    Serial.println("[gemini] resume failed, retrying fresh session");
    gResumeHandle[0] = '\0';
    return geminiConnectOnce(false);
  }
  return false;
}

// Called periodically from audioTask while ST_IDLE.
static void geminiLivePoll(uint32_t now, bool isWifiUp) {
  if (!gWsConnected) return;

  if (!isWifiUp) {
    Serial.println("[gemini] wifi dropped: closing ws");
    geminiLiveClose(false);
    return;
  }

  // Reset conversation memory and close idle TLS socket after GEMINI_MEMORY_MINUTES
  if (now - gLastActivityMs > (uint32_t)GEMINI_MEMORY_MINUTES * 60000UL) {
    Serial.println("[gemini] idle timeout: closing session and clearing memory");
    geminiLiveClose(true);
    return;
  }

  if (!gTls.connected()) {
    gWsConnected = false;
    return;
  }

  uint8_t rxBuf[256];
  while (gTls.available() > 0 && gWsConnected) {
    int n = gTls.read(rxBuf, std::min((size_t)gTls.available(), sizeof(rxBuf)));
    if (n <= 0) break;
    gPingWaiting = false;
    gWsReader.feed(rxBuf, (size_t)n, geminiSetupDataCb, geminiHandleCtrl, nullptr);
    if (gWsReader.hasError()) {
      geminiLiveClose(false);
      return;
    }
  }

  if (gGoAwayPending) {
    geminiLiveClose(false);
    return;
  }

  // Proactive liveness check: close silently-dead sockets if no PONG/data arrives within 10 s
  if (gPingWaiting && (now - gPingSentMs > 10000UL)) {
    Serial.println("[gemini] ping timeout: closing dead socket");
    geminiLiveClose(false);
    return;
  }

  // Keepalive PING every 25 s
  if (now - gLastPingMs >= 25000UL) {
    gLastPingMs = now;
    if (!geminiSendFrame(poo_gemini::WS_OP_PING, nullptr, 0)) {
      geminiLiveClose(false);
    } else {
      gPingSentMs = now;
      gPingWaiting = true;
    }
  }
}

// ---------------------------------------------------------------- Turn execution (push-to-talk)
struct GeminiRingCtx {
  uint8_t *ring;
  size_t ringSize;
  size_t head;
  size_t filled;
  uint8_t carryByte;
  bool hasCarry;
  uint32_t bytesReceived;
};

static void geminiPcmCb(const uint8_t *pcm, size_t len, void *vctx) {
  if (!pcm || len == 0) return;
  GeminiRingCtx *rc = (GeminiRingCtx *)vctx;
  size_t idx = 0;

  // Keep ring writes sample-aligned (16-bit little-endian PCM)
  if (rc->hasCarry) {
    if (rc->ringSize - rc->filled >= 2) {
      size_t pos = (rc->head + rc->filled) % rc->ringSize;
      rc->ring[pos] = rc->carryByte;
      rc->ring[(pos + 1) % rc->ringSize] = pcm[0];
      rc->filled += 2;
      rc->bytesReceived += 2;
    }
    rc->hasCarry = false;
    idx = 1;
  }

  size_t rem = len - idx;
  if (rem & 1) {
    rc->carryByte = pcm[len - 1];
    rc->hasCarry = true;
    rem--;
  }

  size_t avail = rc->ringSize - rc->filled;
  size_t take = std::min(rem, avail & ~((size_t)1));
  if (take > 0) {
    size_t pos = (rc->head + rc->filled) % rc->ringSize;
    size_t first = std::min(take, rc->ringSize - pos);
    memcpy(rc->ring + pos, pcm + idx, first);
    if (take > first) memcpy(rc->ring, pcm + idx + first, take - first);
    rc->filled += take;
    rc->bytesReceived += (uint32_t)take;
  }
}

static void geminiTurnDataCb(const uint8_t *data, size_t len, bool isEnd, void *vctx) {
  gParser.feed(data, len, isEnd, geminiPcmCb, vctx);
  if (isEnd) geminiUpdateResumption();
}

static bool geminiLiveIsWarm() {
  return gWsConnected && gTls.connected() && !gGoAwayPending;
}

static bool geminiSendAudioChunk(const int16_t *pcm16k, size_t samples) {
  if (!pcm16k || samples == 0) return true;
  if (!geminiLiveInit()) return false;
  const uint8_t *raw = (const uint8_t *)pcm16k;
  const size_t totalBytes = samples * 2;
  const char *prefix = poo_gemini::audioChunkPrefix();
  const char *suffix = poo_gemini::audioChunkSuffix();
  const size_t prefixLen = strlen(prefix);
  const size_t suffixLen = strlen(suffix);

  // 3072 raw bytes -> exactly 4096 base64 chars (fits comfortably inside GEMINI_SCRATCH_CAP = 4352)
  memcpy(gScratch, prefix, prefixLen);

  size_t off = 0;
  while (off < totalBytes) {
    size_t n = std::min((size_t)3072, totalBytes - off);
    size_t b64Len = poo_gemini::b64Encode(
        raw + off, n, gScratch + prefixLen, GEMINI_SCRATCH_CAP - prefixLen - suffixLen);
    if (b64Len == 0) return false;
    memcpy(gScratch + prefixLen + b64Len, suffix, suffixLen);
    if (!geminiSendText(gScratch, prefixLen + b64Len + suffixLen)) return false;
    off += n;
  }
  return true;
}

static bool geminiLiveBeginInput() {
  if (!geminiLiveInit() || !geminiLiveIsWarm()) return false;
  static const char ACT_START[] = "{\"realtimeInput\":{\"activityStart\":{}}}";
  if (!geminiSendText(ACT_START, sizeof(ACT_START) - 1)) return false;
  gParser.resetTurn();
  return true;
}

static bool geminiLiveSendInput(const int16_t *pcm16k, size_t samples) {
  return geminiSendAudioChunk(pcm16k, samples);
}

// Non-blocking drain while recording: answers server PINGs and captures GoAway,
// sessionResumptionUpdate, and interim inputTranscription during long turns.
static void geminiLiveDrainWhileRecording() {
  if (!gWsConnected || !gTls.connected()) return;
  uint8_t rxBuf[256];
  while (gTls.available() > 0 && gWsConnected) {
    int n = gTls.read(rxBuf, std::min((size_t)gTls.available(), sizeof(rxBuf)));
    if (n <= 0) break;
    gPingWaiting = false;
    gWsReader.feed(rxBuf, (size_t)n, geminiSetupDataCb, geminiHandleCtrl, nullptr);
    if (gWsReader.hasError()) {
      geminiLiveClose(false);
      return;
    }
  }
}

static bool geminiSendTurnAudio(const int16_t *pcm16k, size_t samples) {
  static const char ACT_START[] = "{\"realtimeInput\":{\"activityStart\":{}}}";
  static const char ACT_END[]   = "{\"realtimeInput\":{\"activityEnd\":{}}}";
  if (!geminiSendText(ACT_START, sizeof(ACT_START) - 1)) return false;
  if (!geminiSendAudioChunk(pcm16k, samples)) return false;
  return geminiSendText(ACT_END, sizeof(ACT_END) - 1);
}

// Shared TLS-drain + 24 kHz streaming playback loop used by both live-input and buffered turns.
template <typename AmpT, typename SetThinkingFn, typename SetPlayingFn, typename SetMouthFn, typename SilenceFn, typename IsInterruptedFn>
static bool geminiLiveReceiveAndPlay(uint32_t t0,
                                     const char *modeLabel,
                                     uint8_t *ring, size_t ringSize, size_t startFill,
                                     float netVolume, AmpT &amp,
                                     SetThinkingFn setThinking, SetPlayingFn setPlaying,
                                     SetMouthFn setMouth, SilenceFn playSilence,
                                     IsInterruptedFn isInterrupted,
                                     char *lastPlayOut, size_t lastPlayCap,
                                     size_t &totalPlayedOut) {
  setThinking();

  GeminiRingCtx rc = {ring, ringSize, 0, 0, 0, false, 0};
  const int AMP_CHUNK = 384; // 16 ms at 24 kHz
  static int16_t mono[AMP_CHUNK];
  static int16_t out[AMP_CHUNK * 2];
  static uint8_t rxBuf[1024];
  static poo_gemini::PitchShifter shifter;
  shifter.reset();
  shifter.setSemitones(cfgGeminiPitch);

  bool playing = false, ended = false, interrupted = false;
  uint32_t lastNet = millis(), firstAudioMs = 0, lastWrite = 0, maxGap = 0, waited = 0, waitStart = 0;
  size_t totalPlayed = 0, minFill = ringSize;
  int gaps = 0;

  while (true) {
    if (isInterrupted()) {
      interrupted = true;
      Serial.println("[gemini] playback interrupted by touch");
      break;
    }

    // 1) Drain incoming TLS bytes up to 16 KB per loop while ring has headroom (backpressure)
    if (!ended) {
      size_t got = 0;
      while (got < 16384 && (ringSize - rc.filled) >= 4096 && gTls.available() > 0 && !ended) {
        size_t freeSpace = ringSize - rc.filled;
        size_t toRead = std::min((size_t)gTls.available(), std::min(sizeof(rxBuf), freeSpace - 1024));
        int n = gTls.read(rxBuf, toRead);
        if (n <= 0) break;
        got += (size_t)n;
        gPingWaiting = false;
        gWsReader.feed(rxBuf, (size_t)n, geminiTurnDataCb, geminiHandleCtrl, &rc);
        lastNet = millis();
        if (gWsReader.hasError()) {
          Serial.println("[gemini] WS frame error during turn");
          geminiLiveClose(false);
          ended = true;
        } else if (gParser.turnComplete || gParser.interrupted) {
          ended = true;
        }
      }
      if (!ended) {
        if ((ringSize - rc.filled) < 4096) {
          // Backpressured because ring is full of healthy audio; do not trip stall timeout
          lastNet = millis();
        } else if (!gWsConnected || !gTls.connected()) {
          ended = true;
        } else if (millis() - lastNet > 12000) {
          Serial.println("[gemini] turn timeout (12 s without data)");
          geminiLiveClose(false);
          ended = true;
        }
      }
    }

    // 2) Start playback once START_FILL (250 ms) is buffered or turn ended
    if (!playing) {
      if (rc.filled >= startFill || (ended && rc.filled >= 2)) {
        playing = true;
        setPlaying();
        if (!firstAudioMs) firstAudioMs = millis() - t0;
        if (waitStart) { waited += millis() - waitStart; waitStart = 0; }
      } else if (ended) {
        break;
      } else {
        vTaskDelay(2);
        continue;
      }
    }

    // 3) Write up to 16 ms from ring buffer to MAX98357A at 24 kHz
    size_t n = std::min(rc.filled / 2, (size_t)AMP_CHUNK);
    if (n == 0) {
      if (ended) break;
      playing = false;
      gaps++;
      waitStart = millis();
      lastWrite = 0;
      vTaskDelay(2);
      continue;
    }
    if (!ended) minFill = std::min(minFill, rc.filled);

    for (size_t k = 0; k < n; k++) {
      size_t pos = (rc.head + 2 * k) % ringSize;
      mono[k] = (int16_t)((uint16_t)ring[pos] | ((uint16_t)ring[(pos + 1) % ringSize] << 8));
    }
    rc.head = (rc.head + 2 * n) % ringSize;
    rc.filled -= 2 * n;
    shifter.process(mono, n);
    double acc = 0;
    for (size_t k = 0; k < n; k++) {
      float s = mono[k] * netVolume;
      if (s > 32767.0f) s = 32767.0f;
      if (s < -32768.0f) s = -32768.0f;
      out[2 * k] = out[2 * k + 1] = (int16_t)s;
      acc += (double)s * s;
    }
    setMouth(fminf(1.0f, sqrtf((float)(acc / n)) / 32768.0f * 6.0f));
    uint32_t nowMs = millis();
    if (lastWrite) maxGap = std::max(maxGap, nowMs - lastWrite);
    amp.write((uint8_t *)out, n * 4);
    lastWrite = millis();
    totalPlayed += n;
  }

  totalPlayedOut = totalPlayed;
  if (interrupted) {
    playSilence(30);
    setMouth(0.0f);
    // If server was still streaming this turn, close WS (keeping gResumeHandle) so stale audio never leaks.
    if (!ended || gGoAwayPending) {
      geminiLiveClose(false);
    }
    gLastActivityMs = millis();
    gLastPingMs = gLastActivityMs;
    return true;
  }

  if (totalPlayed == 0 && !gParser.turnComplete) return false;

  playSilence(100);
  setMouth(0.0f);
  gLastActivityMs = millis();
  gLastPingMs = gLastActivityMs;

  char minBuf[12] = "-";
  if (minFill != ringSize) snprintf(minBuf, sizeof(minBuf), "%ums", (unsigned)(minFill / 48)); // 48 B/ms at 24 kHz 16-bit mono
  snprintf(lastPlayOut, lastPlayCap, "gemini(%s) %.1fs gaps=%d waited=%lums minbuf=%s maxgap=%lums first=%lums",
           modeLabel, (float)totalPlayed / AMP_SAMPLE_RATE, gaps, (unsigned long)waited, minBuf,
           (unsigned long)maxGap, (unsigned long)firstAudioMs);
  Serial.printf("[gemini] %s\n", lastPlayOut);
  if (gParser.heard[0]) Serial.printf("[gemini] heard: %s\n", gParser.heard);
  if (gParser.reply[0]) Serial.printf("[gemini] reply: %s\n", gParser.reply);

  if (gGoAwayPending) {
    geminiLiveClose(false);
  }
  return true;
}

// Finishes an in-progress live-streamed input turn: flushes tail PCM, sends activityEnd,
// and streams 24 kHz reply live. t0 is measured from release (activityEnd).
template <typename AmpT, typename SetThinkingFn, typename SetPlayingFn, typename SetMouthFn, typename SilenceFn, typename IsInterruptedFn>
static bool geminiLiveFinishInput(const int16_t *tailPcm16k, size_t tailSamples,
                                  uint8_t *ring, size_t ringSize, size_t startFill,
                                  float netVolume, AmpT &amp,
                                  SetThinkingFn setThinking, SetPlayingFn setPlaying,
                                  SetMouthFn setMouth, SilenceFn playSilence,
                                  IsInterruptedFn isInterrupted,
                                  char *lastPlayOut, size_t lastPlayCap) {
  static const char ACT_END[] = "{\"realtimeInput\":{\"activityEnd\":{}}}";
  if (tailSamples > 0 && !geminiSendAudioChunk(tailPcm16k, tailSamples)) {
    Serial.println("[gemini] live tail send failed");
    geminiLiveClose(false);
    return false;
  }
  uint32_t t0 = millis();
  if (!geminiSendText(ACT_END, sizeof(ACT_END) - 1)) {
    Serial.println("[gemini] activityEnd send failed");
    geminiLiveClose(false);
    return false;
  }
  size_t totalPlayed = 0;
  return geminiLiveReceiveAndPlay(
      t0, "live", ring, ringSize, startFill, netVolume, amp,
      setThinking, setPlaying, setMouth, playSilence, isInterrupted, lastPlayOut, lastPlayCap, totalPlayed);
}

// Buffered fallback: sends recorded 16 kHz PCM on release (used when WS was cold or offline).
template <typename AmpT, typename SetThinkingFn, typename SetPlayingFn, typename SetMouthFn, typename SilenceFn, typename IsInterruptedFn>
static bool geminiLiveTalk(const int16_t *pcm16k, size_t samples,
                           uint8_t *ring, size_t ringSize, size_t startFill,
                           float netVolume, AmpT &amp,
                           SetThinkingFn setThinking, SetPlayingFn setPlaying,
                           SetMouthFn setMouth, SilenceFn playSilence,
                           IsInterruptedFn isInterrupted,
                           char *lastPlayOut, size_t lastPlayCap) {
  for (int attempt = 0; attempt < 2; attempt++) {
    bool wasReused = geminiLiveIsWarm();
    if (!geminiLiveConnect()) return false;

    uint32_t t0 = millis();
    if (!geminiSendTurnAudio(pcm16k, samples)) {
      if (attempt == 0 && wasReused) {
        Serial.println("[gemini] send failed on warm socket, reconnecting once");
        geminiLiveClose(false);
        continue;
      }
      Serial.println("[gemini] send failed");
      geminiLiveClose(false);
      return false;
    }

    gParser.resetTurn();
    size_t totalPlayed = 0;
    bool ok = geminiLiveReceiveAndPlay(
        t0, "buffered", ring, ringSize, startFill, netVolume, amp,
        setThinking, setPlaying, setMouth, playSilence, isInterrupted, lastPlayOut, lastPlayCap, totalPlayed);
    if (!ok && totalPlayed == 0 && !gParser.turnComplete && wasReused && attempt == 0) {
      Serial.println("[gemini] warm socket dropped before reply, reconnecting once");
      geminiLiveClose(false);
      continue;
    }
    return ok;
  }
  return false;
}
