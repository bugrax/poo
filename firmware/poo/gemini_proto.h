// gemini_proto.h — pure C++17 Gemini Live (BidiGenerateContent) protocol helpers.
// Zero Arduino dependencies so it can be unit-tested directly on the host with clang++.
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace poo_gemini {

// ---------------------------------------------------------------- Base64
static inline size_t b64EncodeLen(size_t inLen) {
  return ((inLen + 2) / 3) * 4;
}

static inline size_t b64Encode(const uint8_t *in, size_t inLen, char *out, size_t outCap) {
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t need = b64EncodeLen(inLen);
  if (outCap < need + 1) return 0;
  size_t o = 0;
  for (size_t i = 0; i < inLen; i += 3) {
    uint32_t v = (uint32_t)in[i] << 16;
    if (i + 1 < inLen) v |= (uint32_t)in[i + 1] << 8;
    if (i + 2 < inLen) v |= (uint32_t)in[i + 2];
    out[o++] = T[(v >> 18) & 0x3F];
    out[o++] = T[(v >> 12) & 0x3F];
    out[o++] = (i + 1 < inLen) ? T[(v >> 6) & 0x3F] : '=';
    out[o++] = (i + 2 < inLen) ? T[v & 0x3F] : '=';
  }
  out[o] = '\0';
  return o;
}

static inline int b64Val(uint8_t c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  if (c == '-') return 62; // URL-safe tolerance
  if (c == '_') return 63;
  return -1;
}

class B64StreamDecoder {
public:
  using ByteCb = void (*)(const uint8_t *data, size_t len, void *ctx);

  void reset() {
    qLen_ = 0;
    outLen_ = 0;
    pad_ = 0;
  }

  void feed(const uint8_t *in, size_t len, ByteCb cb, void *ctx) {
    for (size_t i = 0; i < len; i++) {
      uint8_t c = in[i];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
      if (c == '=') {
        pad_++;
        q_[qLen_++] = 0;
      } else {
        int v = b64Val(c);
        if (v < 0) continue;
        q_[qLen_++] = (uint8_t)v;
      }
      if (qLen_ == 4) {
        uint32_t triple = ((uint32_t)q_[0] << 18) | ((uint32_t)q_[1] << 12) |
                          ((uint32_t)q_[2] << 6) | (uint32_t)q_[3];
        if (outLen_ + 3 > sizeof(out_)) flush(cb, ctx);
        out_[outLen_++] = (uint8_t)((triple >> 16) & 0xFF);
        if (pad_ < 2) out_[outLen_++] = (uint8_t)((triple >> 8) & 0xFF);
        if (pad_ < 1) out_[outLen_++] = (uint8_t)(triple & 0xFF);
        qLen_ = 0;
        pad_ = 0;
      }
    }
    flush(cb, ctx);
  }

  void flush(ByteCb cb, void *ctx) {
    if (outLen_ > 0 && cb) {
      cb(out_, outLen_, ctx);
      outLen_ = 0;
    }
  }

private:
  uint8_t q_[4] = {0};
  uint8_t qLen_ = 0;
  uint8_t pad_ = 0;
  uint8_t out_[256] = {0};
  size_t outLen_ = 0;
};

// ---------------------------------------------------------------- RFC 6455 WebSocket
enum WsOpcode : uint8_t {
  WS_OP_CONT   = 0x0,
  WS_OP_TEXT   = 0x1,
  WS_OP_BINARY = 0x2,
  WS_OP_CLOSE  = 0x8,
  WS_OP_PING   = 0x9,
  WS_OP_PONG   = 0xA,
};

// Encodes a client->server masked WebSocket frame header (FIN=1, MASK=1).
// Returns header length (6, 8, or 14 bytes).
static inline size_t wsEncodeHeader(uint8_t *hdr, uint8_t opcode, uint64_t payloadLen, const uint8_t mask[4]) {
  hdr[0] = (uint8_t)(0x80 | (opcode & 0x0F));
  size_t off = 2;
  if (payloadLen <= 125) {
    hdr[1] = (uint8_t)(0x80 | payloadLen);
  } else if (payloadLen <= 65535) {
    hdr[1] = (uint8_t)(0x80 | 126);
    hdr[2] = (uint8_t)((payloadLen >> 8) & 0xFF);
    hdr[3] = (uint8_t)(payloadLen & 0xFF);
    off = 4;
  } else {
    hdr[1] = (uint8_t)(0x80 | 127);
    for (int i = 0; i < 8; i++) {
      hdr[2 + i] = (uint8_t)((payloadLen >> (56 - 8 * i)) & 0xFF);
    }
    off = 10;
  }
  memcpy(hdr + off, mask, 4);
  return off + 4;
}

static inline void wsMask(uint8_t *buf, size_t len, const uint8_t mask[4], size_t offset = 0) {
  for (size_t i = 0; i < len; i++) {
    buf[i] ^= mask[(offset + i) & 3];
  }
}

class WsFrameReader {
public:
  using DataCb = void (*)(const uint8_t *data, size_t len, bool isEnd, void *ctx);
  using CtrlCb = void (*)(uint8_t opcode, const uint8_t *data, size_t len, void *ctx);

  void reset() {
    st_ = S_B0;
    fin_ = false;
    masked_ = false;
    opcode_ = 0;
    inMsg_ = false;
    extNeed_ = 0;
    extGot_ = 0;
    maskGot_ = 0;
    payloadLeft_ = 0;
    payloadPos_ = 0;
    ctrlLen_ = 0;
    isCtrl_ = false;
    error_ = false;
  }

  bool hasError() const { return error_; }

  void feed(const uint8_t *buf, size_t len, DataCb onData, CtrlCb onCtrl, void *ctx) {
    size_t i = 0;
    while (i < len && !error_) {
      switch (st_) {
        case S_B0: {
          uint8_t b = buf[i++];
          fin_ = (b & 0x80) != 0;
          if ((b & 0x70) != 0) { error_ = true; return; } // RSV bits unsupported
          opcode_ = b & 0x0F;
          isCtrl_ = (opcode_ & 0x08) != 0;
          if (isCtrl_ && !fin_) { error_ = true; return; }
          if (!isCtrl_) {
            if (opcode_ == WS_OP_CONT) {
              if (!inMsg_) { error_ = true; return; }
            } else if (opcode_ == WS_OP_TEXT || opcode_ == WS_OP_BINARY) {
              inMsg_ = true;
            } else {
              error_ = true;
              return;
            }
          }
          st_ = S_B1;
          break;
        }
        case S_B1: {
          uint8_t b = buf[i++];
          masked_ = (b & 0x80) != 0;
          uint8_t l7 = b & 0x7F;
          if (isCtrl_ && l7 > 125) { error_ = true; return; }
          extGot_ = 0;
          maskGot_ = 0;
          payloadPos_ = 0;
          ctrlLen_ = 0;
          if (l7 <= 125) {
            payloadLeft_ = l7;
            st_ = masked_ ? S_MASK : S_PAYLOAD;
          } else if (l7 == 126) {
            extNeed_ = 2;
            st_ = S_EXTLEN;
          } else {
            extNeed_ = 8;
            st_ = S_EXTLEN;
          }
          if (st_ == S_PAYLOAD && payloadLeft_ == 0) {
            finishFrame(onData, onCtrl, ctx);
          }
          break;
        }
        case S_EXTLEN: {
          ext_[extGot_++] = buf[i++];
          if (extGot_ == extNeed_) {
            uint64_t pl = 0;
            for (uint8_t k = 0; k < extNeed_; k++) pl = (pl << 8) | ext_[k];
            payloadLeft_ = pl;
            st_ = masked_ ? S_MASK : S_PAYLOAD;
            if (st_ == S_PAYLOAD && payloadLeft_ == 0) {
              finishFrame(onData, onCtrl, ctx);
            }
          }
          break;
        }
        case S_MASK: {
          mask_[maskGot_++] = buf[i++];
          if (maskGot_ == 4) {
            st_ = S_PAYLOAD;
            if (payloadLeft_ == 0) finishFrame(onData, onCtrl, ctx);
          }
          break;
        }
        case S_PAYLOAD: {
          size_t avail = len - i;
          size_t take = (payloadLeft_ < avail) ? (size_t)payloadLeft_ : avail;
          if (isCtrl_) {
            for (size_t k = 0; k < take; k++) {
              uint8_t ch = buf[i + k];
              if (masked_) ch ^= mask_[(payloadPos_ + k) & 3];
              if (ctrlLen_ < sizeof(ctrlBuf_)) ctrlBuf_[ctrlLen_++] = ch;
            }
            payloadPos_ += take;
            payloadLeft_ -= take;
            i += take;
            if (payloadLeft_ == 0) finishFrame(onData, onCtrl, ctx);
          } else {
            if (masked_) {
              uint8_t tmp[128];
              size_t done = 0;
              while (done < take) {
                size_t chunk = (take - done < sizeof(tmp)) ? (take - done) : sizeof(tmp);
                for (size_t k = 0; k < chunk; k++) {
                  tmp[k] = buf[i + done + k] ^ mask_[(payloadPos_ + done + k) & 3];
                }
                bool isEnd = (payloadLeft_ - (done + chunk) == 0) && fin_;
                if (onData) onData(tmp, chunk, isEnd, ctx);
                done += chunk;
              }
            } else {
              bool isEnd = (payloadLeft_ == take) && fin_;
              if (onData) onData(buf + i, take, isEnd, ctx);
            }
            payloadPos_ += take;
            payloadLeft_ -= take;
            i += take;
            if (payloadLeft_ == 0) {
              if (fin_) inMsg_ = false;
              st_ = S_B0;
            }
          }
          break;
        }
      }
    }
  }

private:
  void finishFrame(DataCb onData, CtrlCb onCtrl, void *ctx) {
    if (isCtrl_) {
      if (onCtrl) onCtrl(opcode_, ctrlBuf_, ctrlLen_, ctx);
    } else if (fin_) {
      if (onData) onData(nullptr, 0, true, ctx);
      inMsg_ = false;
    }
    st_ = S_B0;
  }

  enum State : uint8_t { S_B0, S_B1, S_EXTLEN, S_MASK, S_PAYLOAD };
  State st_ = S_B0;
  bool fin_ = false;
  bool masked_ = false;
  bool isCtrl_ = false;
  bool inMsg_ = false;
  bool error_ = false;
  uint8_t opcode_ = 0;
  uint8_t extNeed_ = 0;
  uint8_t extGot_ = 0;
  uint8_t ext_[8] = {0};
  uint8_t maskGot_ = 0;
  uint8_t mask_[4] = {0};
  uint64_t payloadLeft_ = 0;
  uint64_t payloadPos_ = 0;
  uint8_t ctrlBuf_[125] = {0};
  size_t ctrlLen_ = 0;
};

// ---------------------------------------------------------------- JSON helpers
class JsonWriter {
public:
  JsonWriter(char *buf, size_t cap) : buf_(buf), cap_(cap) {
    if (cap_ > 0) buf_[0] = '\0';
  }

  bool ok() const { return !overflow_; }
  size_t len() const { return len_; }

  void raw(const char *s) {
    if (overflow_) return;
    size_t n = strlen(s);
    if (len_ + n >= cap_) { overflow_ = true; return; }
    memcpy(buf_ + len_, s, n);
    len_ += n;
    buf_[len_] = '\0';
  }

  void ch(char c) {
    if (overflow_) return;
    if (len_ + 1 >= cap_) { overflow_ = true; return; }
    buf_[len_++] = c;
    buf_[len_] = '\0';
  }

  void str(const char *s) {
    ch('"');
    for (; *s && !overflow_; s++) {
      unsigned char c = (unsigned char)*s;
      if (c == '"') raw("\\\"");
      else if (c == '\\') raw("\\\\");
      else if (c == '\n') raw("\\n");
      else if (c == '\r') raw("\\r");
      else if (c == '\t') raw("\\t");
      else if (c < 0x20) {
        char esc[7];
        snprintf(esc, sizeof(esc), "\\u%04x", c);
        raw(esc);
      } else {
        ch((char)c);
      }
    }
    ch('"');
  }

private:
  char *buf_;
  size_t cap_;
  size_t len_ = 0;
  bool overflow_ = false;
};

// Builds the initial BidiGenerateContentSetup JSON frame.
// Note: omits thinkingConfig (defaults to fastest minimal mode on gemini-live-1)
// and omits safetySettings (unsupported in BidiGenerateContentSetup on some models).
static inline size_t buildSetupJson(char *out, size_t cap,
                                    const char *model,
                                    const char *voice,
                                    const char *langCode,
                                    const char *persona,
                                    const char *resumeHandle = nullptr) {
  JsonWriter w(out, cap);
  w.raw("{\"setup\":{\"model\":");
  if (strncmp(model, "models/", 7) == 0) {
    w.str(model);
  } else {
    char fullModel[128];
    snprintf(fullModel, sizeof(fullModel), "models/%s", model);
    w.str(fullModel);
  }
  w.raw(",\"generationConfig\":{\"responseModalities\":[\"AUDIO\"],\"temperature\":0.8,\"speechConfig\":{\"voiceConfig\":{\"prebuiltVoiceConfig\":{\"voiceName\":");
  w.str(voice);
  w.raw("}}");
  // Legacy Gemini 2.5 native-audio models reject speechConfig.languageCode
  if (langCode && langCode[0] && strstr(model, "2.5") == nullptr) {
    w.raw(",\"languageCode\":");
    w.str(langCode);
  }
  w.raw("}}");
  w.raw(",\"systemInstruction\":{\"parts\":[{\"text\":");
  w.str(persona);
  w.raw("}]}");
  w.raw(",\"realtimeInputConfig\":{\"automaticActivityDetection\":{\"disabled\":true}}");
  w.raw(",\"inputAudioTranscription\":{}");
  w.raw(",\"outputAudioTranscription\":{}");
  w.raw(",\"sessionResumption\":");
  if (resumeHandle && resumeHandle[0]) {
    w.raw("{\"handle\":");
    w.str(resumeHandle);
    w.ch('}');
  } else {
    w.raw("{}");
  }
  w.raw("}}");
  return w.ok() ? w.len() : 0;
}

static inline const char *audioChunkPrefix() {
  return "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
}

static inline const char *audioChunkSuffix() {
  return "\"}}}";
}

// ---------------------------------------------------------------- Streaming JSON parser
class GeminiFrameParser {
public:
  using PcmCb = void (*)(const uint8_t *pcm, size_t len, void *ctx);

  // Per-message / per-turn flags & captured metadata
  bool setupComplete = false;
  bool turnComplete = false;
  bool interrupted = false;
  bool goAway = false;
  bool hasResumption = false;
  bool resumable = false;
  char newHandle[256] = {0};
  char heard[256] = {0};
  char reply[512] = {0};

  void resetAll() {
    setupComplete = false;
    turnComplete = false;
    interrupted = false;
    goAway = false;
    hasResumption = false;
    resumable = false;
    newHandle[0] = '\0';
    heard[0] = '\0';
    reply[0] = '\0';
    heardLen_ = 0;
    replyLen_ = 0;
    handleLen_ = 0;
    resetStream();
  }

  void resetTurn() {
    turnComplete = false;
    interrupted = false;
    heard[0] = '\0';
    reply[0] = '\0';
    heardLen_ = 0;
    replyLen_ = 0;
    resetStream();
  }

  void resetStream() {
    st_ = P_VALUE;
    depth_ = 0;
    keyLen_ = 0;
    primLen_ = 0;
    activeTarget_ = T_NONE;
    escape_ = false;
    uLeft_ = 0;
    uVal_ = 0;
    highSurrogate_ = 0;
    b64_.reset();
    for (int i = 0; i < MAX_DEPTH; i++) {
      ctx_[i] = CTX_OTHER;
      isObj_[i] = false;
      expectKey_[i] = false;
      pendingKey_[i][0] = '\0';
    }
  }

  void feed(const uint8_t *data, size_t len, bool isEnd, PcmCb onPcm, void *ctx) {
    pcmCb_ = onPcm;
    pcmCtx_ = ctx;
    for (size_t i = 0; i < len; i++) {
      step((char)data[i]);
    }
    if (isEnd) {
      b64_.flush(onPcm, ctx);
      resetStream();
    }
  }

private:
  static constexpr int MAX_DEPTH = 16;

  enum Ctx : uint8_t {
    CTX_OTHER = 0,
    CTX_ROOT,
    CTX_SERVER_CONTENT,
    CTX_MODEL_TURN,
    CTX_INLINE_DATA,
    CTX_INPUT_TRANS,
    CTX_OUTPUT_TRANS,
    CTX_RESUMPTION,
    CTX_GO_AWAY,
  };

  enum Target : uint8_t {
    T_NONE = 0,
    T_AUDIO_B64,
    T_HEARD,
    T_REPLY,
    T_HANDLE,
  };

  enum State : uint8_t {
    P_VALUE = 0,
    P_KEY,
    P_COLON,
    P_STRING,
    P_PRIM,
  };

  Ctx currentObjCtx() const {
    for (int i = depth_ - 1; i >= 0; i--) {
      if (isObj_[i]) return ctx_[i];
    }
    return CTX_OTHER;
  }

  Ctx childCtxForKey(Ctx parent, const char *key) const {
    if (parent == CTX_ROOT) {
      if (strcmp(key, "serverContent") == 0) return CTX_SERVER_CONTENT;
      if (strcmp(key, "sessionResumptionUpdate") == 0) return CTX_RESUMPTION;
      if (strcmp(key, "goAway") == 0) return CTX_GO_AWAY;
      return CTX_OTHER;
    }
    if (parent == CTX_SERVER_CONTENT) {
      if (strcmp(key, "modelTurn") == 0) return CTX_MODEL_TURN;
      if (strcmp(key, "inputTranscription") == 0) return CTX_INPUT_TRANS;
      if (strcmp(key, "outputTranscription") == 0) return CTX_OUTPUT_TRANS;
      return CTX_OTHER;
    }
    if (parent == CTX_MODEL_TURN) {
      if (strcmp(key, "inlineData") == 0 || strcmp(key, "inline_data") == 0) return CTX_INLINE_DATA;
      return CTX_OTHER;
    }
    return CTX_OTHER;
  }

  void handleKeyComplete() {
    Ctx parent = currentObjCtx();
    if (depth_ > 0 && depth_ <= MAX_DEPTH) {
      strncpy(pendingKey_[depth_ - 1], keyBuf_, sizeof(pendingKey_[0]) - 1);
      pendingKey_[depth_ - 1][sizeof(pendingKey_[0]) - 1] = '\0';
    }
    if (parent == CTX_ROOT) {
      if (strcmp(keyBuf_, "setupComplete") == 0) setupComplete = true;
      else if (strcmp(keyBuf_, "goAway") == 0) goAway = true;
      else if (strcmp(keyBuf_, "sessionResumptionUpdate") == 0) hasResumption = true;
    }
  }

  void enterContainer(bool isObj) {
    if (depth_ >= MAX_DEPTH) { depth_++; return; }
    Ctx c = CTX_OTHER;
    if (depth_ == 0 && isObj) {
      c = CTX_ROOT;
    } else if (depth_ > 0) {
      if (isObj) {
        if (isObj_[depth_ - 1]) {
          c = childCtxForKey(ctx_[depth_ - 1], pendingKey_[depth_ - 1]);
        } else {
          // Object inside an array (e.g. modelTurn.parts[i]): inherit parent object context
          c = currentObjCtx();
        }
      } else {
        c = currentObjCtx();
      }
    }
    ctx_[depth_] = c;
    isObj_[depth_] = isObj;
    expectKey_[depth_] = isObj;
    pendingKey_[depth_][0] = '\0';
    depth_++;
  }

  void exitContainer() {
    if (depth_ <= 0) return;
    depth_--;
    if (depth_ < MAX_DEPTH) {
      pendingKey_[depth_][0] = '\0';
    }
  }

  void beginStringValue() {
    activeTarget_ = T_NONE;
    if (depth_ > 0 && depth_ <= MAX_DEPTH && isObj_[depth_ - 1]) {
      Ctx parent = ctx_[depth_ - 1];
      const char *k = pendingKey_[depth_ - 1];
      if (parent == CTX_INLINE_DATA && strcmp(k, "data") == 0) {
        activeTarget_ = T_AUDIO_B64;
        b64_.reset();
      } else if (parent == CTX_INPUT_TRANS && strcmp(k, "text") == 0) {
        activeTarget_ = T_HEARD;
      } else if (parent == CTX_OUTPUT_TRANS && strcmp(k, "text") == 0) {
        activeTarget_ = T_REPLY;
      } else if (parent == CTX_RESUMPTION && (strcmp(k, "newHandle") == 0 || strcmp(k, "new_handle") == 0)) {
        activeTarget_ = T_HANDLE;
        handleLen_ = 0;
        newHandle[0] = '\0';
      }
    }
  }

  void emitValueByte(uint8_t b) {
    switch (activeTarget_) {
      case T_AUDIO_B64:
        b64_.feed(&b, 1, pcmCb_, pcmCtx_);
        break;
      case T_HEARD:
        if (heardLen_ + 1 < sizeof(heard)) {
          heard[heardLen_++] = (char)b;
          heard[heardLen_] = '\0';
        }
        break;
      case T_REPLY:
        if (replyLen_ + 1 < sizeof(reply)) {
          reply[replyLen_++] = (char)b;
          reply[replyLen_] = '\0';
        }
        break;
      case T_HANDLE:
        if (handleLen_ + 1 < sizeof(newHandle)) {
          newHandle[handleLen_++] = (char)b;
          newHandle[handleLen_] = '\0';
        }
        break;
      default:
        break;
    }
  }

  void emitUtf8(uint32_t cp) {
    if (cp < 0x80) {
      emitValueByte((uint8_t)cp);
    } else if (cp < 0x800) {
      emitValueByte((uint8_t)(0xC0 | (cp >> 6)));
      emitValueByte((uint8_t)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      emitValueByte((uint8_t)(0xE0 | (cp >> 12)));
      emitValueByte((uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
      emitValueByte((uint8_t)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
      emitValueByte((uint8_t)(0xF0 | (cp >> 18)));
      emitValueByte((uint8_t)(0x80 | ((cp >> 12) & 0x3F)));
      emitValueByte((uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
      emitValueByte((uint8_t)(0x80 | (cp & 0x3F)));
    }
  }

  void finishStringValue() {
    if (activeTarget_ == T_AUDIO_B64) {
      b64_.flush(pcmCb_, pcmCtx_);
    }
    activeTarget_ = T_NONE;
    escape_ = false;
    uLeft_ = 0;
    highSurrogate_ = 0;
  }

  void finishPrim() {
    primBuf_[primLen_] = '\0';
    if (depth_ > 0 && depth_ <= MAX_DEPTH && isObj_[depth_ - 1]) {
      Ctx parent = ctx_[depth_ - 1];
      const char *k = pendingKey_[depth_ - 1];
      bool isTrue = (strcmp(primBuf_, "true") == 0);
      bool isFalse = (strcmp(primBuf_, "false") == 0);
      if (parent == CTX_SERVER_CONTENT) {
        if (isTrue && strcmp(k, "turnComplete") == 0) turnComplete = true;
        else if (isTrue && strcmp(k, "interrupted") == 0) interrupted = true;
      } else if (parent == CTX_RESUMPTION) {
        if (strcmp(k, "resumable") == 0) {
          if (isTrue) resumable = true;
          else if (isFalse) resumable = false;
        }
      }
    }
    primLen_ = 0;
  }

  void feedKeyChar(char c) {
    if (keyLen_ + 1 < sizeof(keyBuf_)) {
      keyBuf_[keyLen_++] = c;
      keyBuf_[keyLen_] = '\0';
    }
  }

  static bool isWs(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
  }

  static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }

  void handleUnicodeChar(char c, bool isKey) {
    int hv = hexVal(c);
    uVal_ = (uVal_ << 4) | (uint16_t)(hv >= 0 ? hv : 0);
    if (--uLeft_ == 0) {
      if (isKey) {
        if (uVal_ < 0x80) feedKeyChar((char)uVal_);
      } else {
        if (uVal_ >= 0xD800 && uVal_ <= 0xDBFF) {
          highSurrogate_ = uVal_;
        } else if (uVal_ >= 0xDC00 && uVal_ <= 0xDFFF && highSurrogate_) {
          uint32_t cp = 0x10000 + (((uint32_t)(highSurrogate_ - 0xD800) << 10) | (uint32_t)(uVal_ - 0xDC00));
          highSurrogate_ = 0;
          emitUtf8(cp);
        } else {
          highSurrogate_ = 0;
          emitUtf8(uVal_);
        }
      }
    }
  }

  void step(char c) {
    switch (st_) {
      case P_KEY: {
        if (uLeft_ > 0) { handleUnicodeChar(c, true); return; }
        if (escape_) {
          escape_ = false;
          if (c == 'u') { uLeft_ = 4; uVal_ = 0; return; }
          feedKeyChar(c);
          return;
        }
        if (c == '\\') { escape_ = true; return; }
        if (c == '"') {
          handleKeyComplete();
          st_ = P_COLON;
          return;
        }
        feedKeyChar(c);
        return;
      }
      case P_COLON: {
        if (isWs(c)) return;
        if (c == ':') { st_ = P_VALUE; return; }
        // Tolerate unexpected char
        st_ = P_VALUE;
        step(c);
        return;
      }
      case P_STRING: {
        if (uLeft_ > 0) { handleUnicodeChar(c, false); return; }
        if (escape_) {
          escape_ = false;
          if (c == 'u') { uLeft_ = 4; uVal_ = 0; return; }
          highSurrogate_ = 0;
          if (c == '"') emitValueByte('"');
          else if (c == '\\') emitValueByte('\\');
          else if (c == '/') emitValueByte('/');
          else if (c == 'b') emitValueByte('\b');
          else if (c == 'f') emitValueByte('\f');
          else if (c == 'n') emitValueByte('\n');
          else if (c == 'r') emitValueByte('\r');
          else if (c == 't') emitValueByte('\t');
          else emitValueByte((uint8_t)c);
          return;
        }
        if (c == '\\') { escape_ = true; return; }
        if (c == '"') {
          finishStringValue();
          st_ = P_VALUE;
          return;
        }
        emitValueByte((uint8_t)c);
        return;
      }
      case P_PRIM: {
        if (isWs(c) || c == ',' || c == '}' || c == ']') {
          finishPrim();
          st_ = P_VALUE;
          step(c);
          return;
        }
        if (primLen_ + 1 < sizeof(primBuf_)) {
          primBuf_[primLen_++] = c;
        }
        return;
      }
      case P_VALUE: {
        if (isWs(c)) return;
        if (c == '{') { enterContainer(true); return; }
        if (c == '[') { enterContainer(false); return; }
        if (c == '}') { exitContainer(); return; }
        if (c == ']') { exitContainer(); return; }
        if (c == ',') {
          if (depth_ > 0 && depth_ <= MAX_DEPTH && isObj_[depth_ - 1]) {
            expectKey_[depth_ - 1] = true;
          }
          return;
        }
        if (c == '"') {
          if (depth_ > 0 && depth_ <= MAX_DEPTH && isObj_[depth_ - 1] && expectKey_[depth_ - 1]) {
            expectKey_[depth_ - 1] = false;
            keyLen_ = 0;
            keyBuf_[0] = '\0';
            escape_ = false;
            uLeft_ = 0;
            st_ = P_KEY;
          } else {
            beginStringValue();
            escape_ = false;
            uLeft_ = 0;
            highSurrogate_ = 0;
            st_ = P_STRING;
          }
          return;
        }
        primLen_ = 0;
        if (primLen_ + 1 < sizeof(primBuf_)) primBuf_[primLen_++] = c;
        st_ = P_PRIM;
        return;
      }
    }
  }

  State st_ = P_VALUE;
  int depth_ = 0;
  Ctx ctx_[MAX_DEPTH] = {CTX_OTHER};
  bool isObj_[MAX_DEPTH] = {false};
  bool expectKey_[MAX_DEPTH] = {false};
  char pendingKey_[MAX_DEPTH][40] = {{0}};

  char keyBuf_[40] = {0};
  size_t keyLen_ = 0;
  char primBuf_[16] = {0};
  size_t primLen_ = 0;

  bool escape_ = false;
  uint8_t uLeft_ = 0;
  uint16_t uVal_ = 0;
  uint16_t highSurrogate_ = 0;

  Target activeTarget_ = T_NONE;
  size_t heardLen_ = 0;
  size_t replyLen_ = 0;
  size_t handleLen_ = 0;

  B64StreamDecoder b64_;
  PcmCb pcmCb_ = nullptr;
  void *pcmCtx_ = nullptr;
};

// ---------------------------------------------------------------- 16 kHz -> 24 kHz linear upsampler
// Exact 2:3 ratio: every 2 input samples produce 3 output samples.
class Upsampler16to24 {
public:
  void reset() {
    hasPrev_ = false;
    prev_ = 0;
    phase_ = 0;
  }

  // Returns number of output samples written to `out` (at most (inLen * 3 + 1) / 2).
  size_t process(const int16_t *in, size_t inLen, int16_t *out, size_t outCap) {
    size_t written = 0;
    for (size_t i = 0; i < inLen; i++) {
      int32_t cur = in[i];
      if (!hasPrev_) {
        hasPrev_ = true;
        prev_ = cur;
        if (written < outCap) out[written++] = (int16_t)cur;
        phase_ = 1;
        continue;
      }
      if (phase_ == 1) {
        // Position 2/3 between prev and cur, then 4/3 -> wait: emit at 2/3 and 1
        // Clean 2-in -> 3-out cadence:
        // Input indices: x[0], x[1], x[2], x[3], ...
        // Output at:     0,    2/3,  4/3,  2,    8/3, ...
        // Step from prev=x[0] to cur=x[1]: emit lerp(prev, cur, 2/3)
        if (written < outCap) out[written++] = clamp16((prev_ + 2 * cur) / 3);
        phase_ = 2;
      } else {
        // Step from prev=x[1] to cur=x[2]: emit lerp(prev, cur, 1/3) and cur
        if (written < outCap) out[written++] = clamp16((2 * prev_ + cur) / 3);
        if (written < outCap) out[written++] = (int16_t)cur;
        phase_ = 1;
      }
      prev_ = cur;
    }
    return written;
  }

  // Emits the trailing sample at the end of a non-streaming clip (if phase_ == 2).
  size_t flush(int16_t *out, size_t outCap) {
    if (hasPrev_ && phase_ == 2 && outCap > 0) {
      out[0] = (int16_t)prev_;
      phase_ = 1;
      return 1;
    }
    return 0;
  }

private:
  static inline int16_t clamp16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
  }

  bool hasPrev_ = false;
  int32_t prev_ = 0;
  uint8_t phase_ = 0;
};

// ---------------------------------------------------------------- Real-time Cartoon pitch shifter
// Dual-tap Hann-windowed delay-line pitch shifter (preserves natural speaking speed).
// Zero dynamic allocation; 4 KB state buffer. At 0 semitones it is a bit-exact passthrough.
class PitchShifter {
public:
  static constexpr size_t BUF_SIZE = 2048;
  static constexpr size_t BUF_MASK = BUF_SIZE - 1;
  static constexpr float WIN_LEN = 768.0f; // 32 ms window at 24 kHz

  void reset() {
    memset(buf_, 0, sizeof(buf_));
    writeIdx_ = 0;
    phase_ = 0.0f;
  }

  void setSemitones(float st) {
    if (st < 0.0f) st = 0.0f;
    if (st > 12.0f) st = 12.0f;
    semitones_ = st;
    ratio_ = (st > 0.05f) ? powf(2.0f, st / 12.0f) : 1.0f;
  }

  float semitones() const { return semitones_; }

  void process(int16_t *samples, size_t n) {
    if (!samples || n == 0 || ratio_ <= 1.001f) return;
    static constexpr float kTwoPi = 6.28318530717958647692f;
    const float phaseInc = (ratio_ - 1.0f) / WIN_LEN;

    for (size_t i = 0; i < n; i++) {
      buf_[writeIdx_ & BUF_MASK] = samples[i];

      float phA = phase_;
      float phB = phase_ + 0.5f;
      if (phB >= 1.0f) phB -= 1.0f;

      float sA = readDelayed((1.0f - phA) * WIN_LEN);
      float sB = readDelayed((1.0f - phB) * WIN_LEN);

      float wA = 0.5f - 0.5f * cosf(kTwoPi * phA);
      float wB = 0.5f - 0.5f * cosf(kTwoPi * phB);
      float y = sA * wA + sB * wB;

      if (y > 32767.0f) y = 32767.0f;
      if (y < -32768.0f) y = -32768.0f;
      samples[i] = static_cast<int16_t>(y);

      phase_ += phaseInc;
      if (phase_ >= 1.0f) phase_ -= 1.0f;
      writeIdx_++;
    }
  }

private:
  float readDelayed(float delay) const {
    float readPos = static_cast<float>(writeIdx_) - delay;
    int32_t i0 = static_cast<int32_t>(floorf(readPos));
    float frac = readPos - static_cast<float>(i0);
    float v0 = static_cast<float>(buf_[static_cast<size_t>(i0) & BUF_MASK]);
    float v1 = static_cast<float>(buf_[static_cast<size_t>(i0 + 1) & BUF_MASK]);
    return v0 + (v1 - v0) * frac;
  }

  int16_t buf_[BUF_SIZE] = {0};
  size_t writeIdx_ = 0;
  float phase_ = 0.0f;
  float semitones_ = 0.0f;
  float ratio_ = 1.0f;
};

} // namespace poo_gemini
