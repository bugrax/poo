// test_live_mac.cpp — 1:1 macOS simulator of Poo's serverless ESP32-S3 Gemini Live firmware.
//
// Uses the EXACT firmware headers (certs.h, persona.h, gemini_proto.h) and mirrors
// firmware/poo/gemini_live.h + poo.ino:
//   - Keeps a single warm TLS + WebSocket connection open across turns (never closes after a reply)
//   - Live mic input streaming while holding/speaking (300 ms tap guard -> activityStart ->
//     96 ms / 3072-byte 16 kHz PCM chunks live -> activityEnd on Enter, NO duration cap on warm WS)
//   - Automatic 15 s buffered fallback if the WebSocket is cold when you start talking
//   - Keepalive PING every 25 s, closes dead sockets if no PONG within 10 s
//   - Handles GoAway + sessionResumptionUpdate transparently (resumes on next turn)
//   - Clears memory and closes idle socket after 10 minutes of silence
//   - Streams 24 kHz PCM live to `sox` `play` starting at START_FILL = 12000 bytes (250 ms)
//
// Build (macOS with Homebrew OpenSSL 3 + sox):
//   clang++ -std=c++17 -Wall -Wextra -Werror \
//     -I firmware/poo -I /opt/homebrew/opt/openssl@3/include \
//     -L /opt/homebrew/opt/openssl@3/lib \
//     tests/test_live_mac.cpp -lssl -lcrypto -o /tmp/test_live_mac
//
// Run:
//   /tmp/test_live_mac --mic                  # interactive 1:1 live-streaming loop (unlimited on warm WS)
//   /tmp/test_live_mac --mic 15               # optional explicit max seconds per turn
//   /tmp/test_live_mac --text "Hi Poo!"       # one-shot scripted turn
//
// SECURITY: GEMINI_API_KEY is read from the environment or gitignored firmware/poo/secrets.h
// and is never printed.
#define POO_HOST_TEST 1
#define POO_GEMINI_LIVE 1

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "certs.h"
#include "gemini_proto.h"
#include "persona.h"

namespace {

constexpr const char *GEMINI_HOST = "generativelanguage.googleapis.com";
constexpr const char *GEMINI_PORT = "443";
constexpr size_t START_FILL_BYTES = 12000;          // 250 ms at 24 kHz, 16-bit, mono (matches poo.ino)
constexpr size_t MIN_REC_BYTES = 32000 * 3 / 10;          // 300 ms tap threshold (matches poo.ino)
constexpr size_t LIVE_MIN_START_BYTES = 32000 * 35 / 100; // 350 ms (> tap threshold, prevents orphaned activityStart)
constexpr size_t LIVE_CHUNK_BYTES = 3072;           // 96 ms at 16 kHz -> exact 4096 base64 chars
constexpr int FALLBACK_REC_MAX_SEC = 15;            // matches REC_MAX_SEC in config.h
constexpr size_t FALLBACK_REC_MAX_BYTES = 32000 * FALLBACK_REC_MAX_SEC;
constexpr long MEMORY_TIMEOUT_MS = 10 * 60 * 1000L; // matches GEMINI_MEMORY_MINUTES = 10
constexpr long PING_INTERVAL_MS = 25000L;
constexpr long PONG_TIMEOUT_MS = 10000L;

using Clock = std::chrono::steady_clock;
static long elapsedMs(Clock::time_point t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
}

static bool loadGoogleRoots(SSL_CTX *ctx) {
  X509_STORE *store = SSL_CTX_get_cert_store(ctx);
  if (!store) return false;
  BIO *bio = BIO_new_mem_buf(GOOGLE_ROOTS, static_cast<int>(std::strlen(GOOGLE_ROOTS)));
  if (!bio) return false;
  int loaded = 0;
  while (X509 *cert = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr)) {
    if (X509_STORE_add_cert(store, cert) == 1) loaded++;
    X509_free(cert);
  }
  ERR_clear_error();
  BIO_free(bio);
  return loaded > 0;
}

static int tcpConnect(const char *host, const char *port) {
  struct addrinfo hints {};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = nullptr;
  if (getaddrinfo(host, port, &hints, &res) != 0) return -1;
  int fd = -1;
  for (auto *p = res; p; p = p->ai_next) {
    fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
    if (fd < 0) continue;
    if (connect(fd, p->ai_addr, p->ai_addrlen) == 0) break;
    close(fd);
    fd = -1;
  }
  freeaddrinfo(res);
  return fd;
}

static bool sslWriteAll(SSL *ssl, const uint8_t *data, size_t len) {
  size_t off = 0;
  while (off < len) {
    int n = SSL_write(ssl, data + off, static_cast<int>(len - off));
    if (n <= 0) return false;
    off += static_cast<size_t>(n);
  }
  return true;
}

static bool wsSendFrame(SSL *ssl, uint8_t opcode, const uint8_t *payload, size_t len) {
  if (!ssl) return false;
  uint8_t mask[4];
  if (RAND_bytes(mask, sizeof(mask)) != 1) return false;
  uint8_t hdr[14];
  size_t hlen = poo_gemini::wsEncodeHeader(hdr, opcode, len, mask);
  if (!sslWriteAll(ssl, hdr, hlen)) return false;
  std::vector<uint8_t> masked(payload, payload + len);
  poo_gemini::wsMask(masked.data(), masked.size(), mask, 0);
  return masked.empty() || sslWriteAll(ssl, masked.data(), masked.size());
}

static bool wsSendText(SSL *ssl, const std::string &s) {
  return wsSendFrame(ssl, poo_gemini::WS_OP_TEXT, reinterpret_cast<const uint8_t *>(s.data()), s.size());
}

static bool sendAudioChunks(SSL *ssl, const uint8_t *pcm, size_t len) {
  if (len == 0) return true;
  const char *prefix = poo_gemini::audioChunkPrefix();
  const char *suffix = poo_gemini::audioChunkSuffix();
  char b64[4200];
  for (size_t off = 0; off < len; off += LIVE_CHUNK_BYTES) {
    size_t take = std::min(LIVE_CHUNK_BYTES, len - off);
    size_t bl = poo_gemini::b64Encode(pcm + off, take, b64, sizeof(b64));
    std::string frame = std::string(prefix) + std::string(b64, bl) + suffix;
    if (!wsSendText(ssl, frame)) return false;
  }
  return true;
}

static bool sendAudioTurn(SSL *ssl, const std::vector<uint8_t> &pcmIn) {
  if (!wsSendText(ssl, "{\"realtimeInput\":{\"activityStart\":{}}}")) return false;
  if (!sendAudioChunks(ssl, pcmIn.data(), pcmIn.size())) return false;
  return wsSendText(ssl, "{\"realtimeInput\":{\"activityEnd\":{}}}");
}

static bool sendTextTurn(SSL *ssl, const std::string &textPrompt) {
  char escBuf[1024];
  poo_gemini::JsonWriter jw(escBuf, sizeof(escBuf));
  jw.raw("{\"realtimeInput\":{\"text\":");
  jw.str(textPrompt.c_str());
  jw.raw("}}");
  return jw.ok() && wsSendText(ssl, std::string(escBuf, jw.len()));
}

static std::vector<uint8_t> loadPcmOrWav(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "Failed to open input file: %s\n", path.c_str());
    std::exit(2);
  }
  std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (raw.size() >= 12 && std::memcmp(raw.data(), "RIFF", 4) == 0 && std::memcmp(raw.data() + 8, "WAVE", 4) == 0) {
    size_t pos = 12;
    while (pos + 8 <= raw.size()) {
      uint32_t sz = static_cast<uint32_t>(raw[pos + 4]) |
                    (static_cast<uint32_t>(raw[pos + 5]) << 8) |
                    (static_cast<uint32_t>(raw[pos + 6]) << 16) |
                    (static_cast<uint32_t>(raw[pos + 7]) << 24);
      if (std::memcmp(raw.data() + pos, "data", 4) == 0) {
        size_t start = pos + 8;
        size_t end = std::min(raw.size(), start + static_cast<size_t>(sz));
        return std::vector<uint8_t>(raw.begin() + static_cast<ptrdiff_t>(start), raw.begin() + static_cast<ptrdiff_t>(end));
      }
      pos += 8 + sz + (sz & 1);
    }
  }
  return raw;
}

static void writeWav24k(const std::string &path, const std::vector<uint8_t> &pcm) {
  std::ofstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "Failed to open output WAV: %s\n", path.c_str());
    return;
  }
  auto w32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
  auto w16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
  uint32_t dataBytes = static_cast<uint32_t>(pcm.size());
  f.write("RIFF", 4);
  w32(36 + dataBytes);
  f.write("WAVEfmt ", 8);
  w32(16);
  w16(1);
  w16(1);
  w32(24000);
  w32(24000 * 2);
  w16(2);
  w16(16);
  f.write("data", 4);
  w32(dataBytes);
  f.write(reinterpret_cast<const char *>(pcm.data()), static_cast<std::streamsize>(pcm.size()));
}

struct PlayProc {
  pid_t pid = -1;
  int writeFd = -1;

  bool start() {
    close(false);
    int pfd[2];
    if (pipe(pfd) != 0) return false;
    pid_t child = fork();
    if (child < 0) {
      ::close(pfd[0]);
      ::close(pfd[1]);
      return false;
    }
    if (child == 0) {
      dup2(pfd[0], STDIN_FILENO);
      ::close(pfd[0]);
      ::close(pfd[1]);
      const char *args[] = {"play", "-q", "--buffer", "2048", "-t", "raw",
                            "-r", "24000", "-e", "signed-integer", "-b", "16", "-c", "1", "-", nullptr};
      execvp("play", const_cast<char *const *>(args));
      _exit(127);
    }
    ::close(pfd[0]);
    pid = child;
    writeFd = pfd[1];
    return true;
  }

  bool writeAll(const uint8_t *data, size_t len) {
    if (writeFd < 0) return false;
    size_t off = 0;
    while (off < len) {
      ssize_t n = write(writeFd, data + off, len - off);
      if (n <= 0) return false;
      off += static_cast<size_t>(n);
    }
    return true;
  }

  void close(bool abortNow) {
    if (writeFd >= 0) {
      ::close(writeFd);
      writeFd = -1;
    }
    if (pid > 0) {
      if (abortNow) kill(pid, SIGINT);
      int status = 0;
      waitpid(pid, &status, 0);
      pid = -1;
    }
  }
};

static std::string readKeyFromSecrets(const char *path) {
  std::ifstream f(path);
  if (!f) return {};
  std::string line;
  const std::string tag = "#define";
  while (std::getline(f, line)) {
    size_t d = line.find(tag);
    if (d == std::string::npos) continue;
    size_t k = line.find("GEMINI_API_KEY", d + tag.size());
    if (k == std::string::npos) continue;
    size_t q1 = line.find('"', k);
    if (q1 == std::string::npos) continue;
    size_t q2 = line.find('"', q1 + 1);
    if (q2 == std::string::npos) continue;
    std::string val = line.substr(q1 + 1, q2 - q1 - 1);
    if (val != "your-gemini-api-key") return val;
  }
  return {};
}

// Persistent Gemini Live client mirroring firmware/poo/gemini_live.h 1:1.
struct LiveClient {
  SSL_CTX *sslCtx = nullptr;
  SSL *ssl = nullptr;
  int fd = -1;
  bool connected = false;
  bool goAwayPending = false;
  bool pingWaiting = false;
  bool gotResumption = false;
  std::string savedHandle;
  Clock::time_point lastActivity;
  Clock::time_point lastPing;
  Clock::time_point pingSent;

  std::string apiKey;
  std::string model = "gemini-live-1";
  std::string voice = "Puck";
  std::string lang = "auto";
  float pitchSemitones = 0.0f;
  bool livePlay = true;
  bool interactive = false;
  bool interruptNext = false;
  bool saveWav = false;

  poo_gemini::WsFrameReader reader;
  poo_gemini::GeminiFrameParser parser;
  poo_gemini::PitchShifter shifter;
  uint8_t pcmCarryByte = 0;
  bool pcmHasCarry = false;

  // Per-turn streaming state
  std::vector<uint8_t> pcmAll;
  std::vector<uint8_t> prebuf;
  PlayProc player;
  bool startedPlay = false;
  Clock::time_point turnStart;
  long firstChunkMs = -1;
  long playStartMs = -1;
  size_t totalBytes = 0;

  bool isWarm() const {
    return connected && ssl && !goAwayPending;
  }

  void updateResumption() {
    if (parser.hasResumption) {
      gotResumption = true;
      if (parser.resumable && parser.newHandle[0]) {
        savedHandle = parser.newHandle;
      }
      parser.hasResumption = false;
    }
    if (parser.goAway) {
      goAwayPending = true;
      parser.goAway = false;
      std::printf("[gemini] server requested reconnect (GoAway)\n");
      std::fflush(stdout);
    }
  }

  static void onPcm(const uint8_t *pcm, size_t len, void *vctx) {
    if (!pcm || len == 0) return;
    auto *c = static_cast<LiveClient *>(vctx);
    if (c->firstChunkMs < 0) c->firstChunkMs = elapsedMs(c->turnStart);

    // Sample-align incoming bytes before optional Cartoon pitch shift
    std::vector<uint8_t> aligned;
    if (c->pcmHasCarry) {
      aligned.reserve(len + 1);
      aligned.push_back(c->pcmCarryByte);
      aligned.insert(aligned.end(), pcm, pcm + len);
      c->pcmHasCarry = false;
    } else {
      aligned.assign(pcm, pcm + len);
    }
    if (aligned.size() & 1) {
      c->pcmCarryByte = aligned.back();
      c->pcmHasCarry = true;
      aligned.pop_back();
    }
    if (aligned.empty()) return;

    if (c->pitchSemitones > 0.05f) {
      c->shifter.process(reinterpret_cast<int16_t *>(aligned.data()), aligned.size() / 2);
    }

    c->totalBytes += aligned.size();
    if (c->saveWav) c->pcmAll.insert(c->pcmAll.end(), aligned.begin(), aligned.end());
    if (!c->livePlay || c->player.writeFd < 0) return;
    if (!c->startedPlay) {
      c->prebuf.insert(c->prebuf.end(), aligned.begin(), aligned.end());
      if (c->prebuf.size() >= START_FILL_BYTES) {
        c->startedPlay = true;
        c->playStartMs = elapsedMs(c->turnStart);
        std::printf("[live] START_FILL (250 ms) -> playback started at %ld ms\n", c->playStartMs);
        std::fflush(stdout);
        c->player.writeAll(c->prebuf.data(), c->prebuf.size());
        c->prebuf.clear();
      }
    } else {
      c->player.writeAll(aligned.data(), aligned.size());
    }
  }

  static void onSetupData(const uint8_t *data, size_t len, bool isEnd, void *vctx) {
    auto *c = static_cast<LiveClient *>(vctx);
    c->parser.feed(data, len, isEnd, nullptr, nullptr);
    if (isEnd) c->updateResumption();
  }

  static void onTurnData(const uint8_t *data, size_t len, bool isEnd, void *vctx) {
    auto *c = static_cast<LiveClient *>(vctx);
    c->parser.feed(data, len, isEnd, onPcm, c);
    if (isEnd) c->updateResumption();
  }

  static void onCtrl(uint8_t opcode, const uint8_t *data, size_t len, void *vctx) {
    auto *c = static_cast<LiveClient *>(vctx);
    if (opcode == poo_gemini::WS_OP_PING) {
      wsSendFrame(c->ssl, poo_gemini::WS_OP_PONG, data, len);
    } else if (opcode == poo_gemini::WS_OP_PONG) {
      c->pingWaiting = false;
    } else if (opcode == poo_gemini::WS_OP_CLOSE) {
      uint16_t code = (len >= 2) ? static_cast<uint16_t>((data[0] << 8) | data[1]) : 0;
      std::string reason(len > 2 ? reinterpret_cast<const char *>(data + 2) : "", len > 2 ? len - 2 : 0);
      std::fprintf(stderr, "[gemini] server closed ws (code=%u %s)\n", static_cast<unsigned>(code), reason.c_str());
      c->connected = false;
    }
  }

  void closeConn(bool clearHistory = false) {
    if (connected && ssl) {
      uint8_t closeCode[2] = {0x03, 0xE8};
      wsSendFrame(ssl, poo_gemini::WS_OP_CLOSE, closeCode, 2);
    }
    if (ssl) {
      SSL_shutdown(ssl);
      SSL_free(ssl);
      ssl = nullptr;
    }
    if (fd >= 0) {
      close(fd);
      fd = -1;
    }
    connected = false;
    goAwayPending = false;
    pingWaiting = false;
    reader.reset();
    if (clearHistory) savedHandle.clear();
  }

  bool connectOnce(bool useResume) {
    closeConn(false);
    auto t0 = Clock::now();
    fd = tcpConnect(GEMINI_HOST, GEMINI_PORT);
    if (fd < 0) { std::fprintf(stderr, "[gemini] TCP connect failed\n"); return false; }

    ssl = SSL_new(sslCtx);
    SSL_set_tlsext_host_name(ssl, GEMINI_HOST);
    SSL_set1_host(ssl, GEMINI_HOST);
    SSL_set_fd(ssl, fd);
    if (SSL_connect(ssl) != 1) {
      std::fprintf(stderr, "[gemini] TLS handshake failed (verify=%ld)\n", SSL_get_verify_result(ssl));
      closeConn(false);
      return false;
    }

    uint8_t keyRaw[16];
    RAND_bytes(keyRaw, sizeof(keyRaw));
    char wsKey[32];
    poo_gemini::b64Encode(keyRaw, sizeof(keyRaw), wsKey, sizeof(wsKey));

    std::string req = std::string("GET /ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key=") +
                      apiKey + " HTTP/1.1\r\nHost: " + GEMINI_HOST +
                      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " +
                      wsKey + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!sslWriteAll(ssl, reinterpret_cast<const uint8_t *>(req.data()), req.size())) {
      closeConn(false);
      return false;
    }

    std::string hdrBuf;
    char tmp[512];
    size_t hdrEnd = std::string::npos;
    while ((hdrEnd = hdrBuf.find("\r\n\r\n")) == std::string::npos) {
      int n = SSL_read(ssl, tmp, sizeof(tmp));
      if (n <= 0) { closeConn(false); return false; }
      hdrBuf.append(tmp, static_cast<size_t>(n));
    }
    if (hdrBuf.find(" 101 ") == std::string::npos) {
      std::fprintf(stderr, "[gemini] WS upgrade rejected: %s\n", hdrBuf.substr(0, hdrBuf.find("\r\n")).c_str());
      closeConn(false);
      return false;
    }
    std::string leftover = hdrBuf.substr(hdrEnd + 4);

    const char *langCode = (lang == "tr") ? "tr-TR" : (lang == "en" ? "en-US" : "");
    char setupBuf[4352];
    size_t setupLen = poo_gemini::buildSetupJson(
        setupBuf, sizeof(setupBuf), model.c_str(), voice.c_str(), langCode, POO_PERSONA,
        (useResume && !savedHandle.empty()) ? savedHandle.c_str() : nullptr);
    if (setupLen == 0) { closeConn(false); return false; }

    reader.reset();
    parser.resetAll();
    connected = true;
    if (!wsSendText(ssl, std::string(setupBuf, setupLen))) { closeConn(false); return false; }

    if (!leftover.empty()) {
      reader.feed(reinterpret_cast<const uint8_t *>(leftover.data()), leftover.size(), onSetupData, onCtrl, this);
    }
    uint8_t rx[4096];
    while (connected && !parser.setupComplete) {
      int n = SSL_read(ssl, rx, sizeof(rx));
      if (n <= 0) { connected = false; break; }
      reader.feed(rx, static_cast<size_t>(n), onSetupData, onCtrl, this);
    }
    if (!connected || !parser.setupComplete) {
      std::fprintf(stderr, "[gemini] setupComplete not received\n");
      closeConn(false);
      return false;
    }
    lastActivity = Clock::now();
    lastPing = lastActivity;
    pingWaiting = false;
    goAwayPending = false;
    std::printf("[gemini] connected (%s, voice=%s, lang=%s%s, %ld ms)\n",
                model.c_str(), voice.c_str(), langCode[0] ? langCode : "auto",
                (useResume && !savedHandle.empty()) ? ", resumed" : "", elapsedMs(t0));
    std::fflush(stdout);
    return true;
  }

  bool ensureConnected() {
    if (isWarm()) return true;
    bool tryResume = !savedHandle.empty();
    if (connectOnce(tryResume)) return true;
    if (tryResume) {
      std::printf("[gemini] resume failed, retrying fresh session\n");
      savedHandle.clear();
      return connectOnce(false);
    }
    return false;
  }

  void pollIdle() {
    if (!connected || !ssl) return;
    if (elapsedMs(lastActivity) > MEMORY_TIMEOUT_MS) {
      std::printf("\n[gemini] idle timeout (10 min): closing session and clearing memory\n");
      closeConn(true);
      return;
    }

    uint8_t rx[1024];
    while (connected) {
      bool canRead = SSL_pending(ssl) > 0;
      if (!canRead) {
        struct pollfd pfd { fd, POLLIN, 0 };
        if (poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR))) {
          canRead = true;
        }
      }
      if (!canRead) break;
      int n = SSL_read(ssl, rx, sizeof(rx));
      if (n <= 0) {
        std::fprintf(stderr, "\n[gemini] idle socket closed by peer\n");
        closeConn(false);
        return;
      }
      pingWaiting = false;
      reader.feed(rx, static_cast<size_t>(n), onSetupData, onCtrl, this);
    }

    if (goAwayPending) {
      closeConn(false);
      return;
    }
    if (pingWaiting && elapsedMs(pingSent) > PONG_TIMEOUT_MS) {
      std::fprintf(stderr, "\n[gemini] ping timeout: closing dead socket\n");
      closeConn(false);
      return;
    }
    if (elapsedMs(lastPing) >= PING_INTERVAL_MS) {
      lastPing = Clock::now();
      if (!wsSendFrame(ssl, poo_gemini::WS_OP_PING, nullptr, 0)) {
        closeConn(false);
      } else {
        pingSent = Clock::now();
        pingWaiting = true;
      }
    }
  }

  bool beginLiveInput() {
    if (!isWarm()) return false;
    if (!wsSendText(ssl, "{\"realtimeInput\":{\"activityStart\":{}}}")) return false;
    parser.resetTurn();
    return true;
  }

  bool sendLiveChunk(const uint8_t *pcm, size_t len) {
    return sendAudioChunks(ssl, pcm, len);
  }

  bool receiveAndPlay(const char *label, const char *modeLabel) {
    pcmAll.clear();
    prebuf.clear();
    pcmHasCarry = false;
    shifter.reset();
    shifter.setSemitones(pitchSemitones);
    startedPlay = false;
    firstChunkMs = -1;
    playStartMs = -1;
    totalBytes = 0;
    interruptNext = false;

    bool interruptedByUser = false;
    uint8_t rx[4096];
    while (connected && !parser.turnComplete && !parser.interrupted) {
      if (interactive) {
        struct pollfd fds[2];
        fds[0].fd = fd;
        fds[0].events = POLLIN;
        fds[1].fd = STDIN_FILENO;
        fds[1].events = POLLIN;
        int rc = poll(fds, 2, 20);
        if (rc > 0 && (fds[1].revents & POLLIN)) {
          char line[64];
          ssize_t rn = read(STDIN_FILENO, line, sizeof(line));
          (void)rn;
          interruptedByUser = true;
          break;
        }
        if (SSL_pending(ssl) <= 0 && !(rc > 0 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR)))) {
          continue;
        }
      }
      int n = SSL_read(ssl, rx, sizeof(rx));
      if (n <= 0) { connected = false; break; }
      pingWaiting = false;
      reader.feed(rx, static_cast<size_t>(n), onTurnData, onCtrl, this);
    }

    if (interruptedByUser) {
      player.close(true);
      std::printf("\n[live] %s interrupted by Enter — starting next turn!\n", label);
      std::fflush(stdout);
      // Close WS (keeping savedHandle) because server was still streaming this turn
      closeConn(false);
      interruptNext = true;
      return true;
    }

    if (totalBytes == 0 && !parser.turnComplete) {
      player.close(true);
      return false;
    }

    if (livePlay && !startedPlay && !prebuf.empty() && player.writeFd >= 0) {
      startedPlay = true;
      playStartMs = elapsedMs(turnStart);
      std::printf("[live] %s: short reply -> playback started at %ld ms\n", label, playStartMs);
      player.writeAll(prebuf.data(), prebuf.size());
      prebuf.clear();
    }
    long turnCompleteMs = elapsedMs(turnStart);
    std::printf("[live] %s (%s): first_chunk=%ld ms, play_start=%ld ms, turn_complete=%ld ms, audio=%.2f s, resumption=%s\n",
                label, modeLabel, firstChunkMs, playStartMs, turnCompleteMs,
                static_cast<double>(totalBytes) / 48000.0,
                gotResumption ? "yes" : "no");
    if (parser.heard[0]) std::printf("[live] %s heard: %s\n", label, parser.heard);
    if (parser.reply[0]) std::printf("[live] %s reply: %s\n", label, parser.reply);
    std::fflush(stdout);

    // Let `play` drain cleanly while still allowing Enter to interrupt mid-playback
    if (player.writeFd >= 0) {
      ::close(player.writeFd);
      player.writeFd = -1;
    }
    if (player.pid > 0) {
      while (true) {
        int status = 0;
        pid_t r = waitpid(player.pid, &status, interactive ? WNOHANG : 0);
        if (r == player.pid || r < 0) { player.pid = -1; break; }
        if (interactive) {
          struct pollfd pfd { STDIN_FILENO, POLLIN, 0 };
          if (poll(&pfd, 1, 30) > 0 && (pfd.revents & POLLIN)) {
            char line[64];
            ssize_t rn = read(STDIN_FILENO, line, sizeof(line));
            (void)rn;
            kill(player.pid, SIGINT);
            waitpid(player.pid, &status, 0);
            player.pid = -1;
            std::printf("[live] %s interrupted by Enter — starting next turn!\n", label);
            std::fflush(stdout);
            interruptNext = true;
            break;
          }
        }
      }
    }

    lastActivity = Clock::now();
    lastPing = lastActivity;
    if (goAwayPending) closeConn(false);
    return true;
  }

  // Live push-to-talk input streaming (matches poo.ino + gemini_live.h 1:1).
  bool runMicLiveTurn(const char *label, int maxSec) {
    int pfd[2];
    if (pipe(pfd) != 0) { std::fprintf(stderr, "pipe() failed\n"); return false; }

    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return false; }
    if (pid == 0) {
      dup2(pfd[1], STDOUT_FILENO);
      close(pfd[0]);
      close(pfd[1]);
      if (maxSec > 0) {
        char secStr[16];
        std::snprintf(secStr, sizeof(secStr), "%d", maxSec);
        const char *args[] = {"rec", "-q", "-t", "raw", "-r", "16000", "-e", "signed-integer",
                              "-b", "16", "-c", "1", "-", "trim", "0", secStr, nullptr};
        execvp("rec", const_cast<char *const *>(args));
      } else {
        const char *args[] = {"rec", "-q", "-t", "raw", "-r", "16000", "-e", "signed-integer",
                              "-b", "16", "-c", "1", "-", nullptr};
        execvp("rec", const_cast<char *const *>(args));
      }
      _exit(127);
    }
    close(pfd[1]);

    std::vector<uint8_t> buf;
    uint8_t tmp[4096];
    size_t totalIn = 0;
    size_t sentOff = 0;
    bool wrapped = false;
    bool liveActive = false;
    bool liveFailed = false;
    bool stopping = false;
    auto tRec = Clock::now();
    long lastPrint = -200;

    while (true) {
      struct pollfd fds[3];
      fds[0].fd = pfd[0];
      fds[0].events = POLLIN;
      fds[1].fd = STDIN_FILENO;
      fds[1].events = stopping ? 0 : POLLIN;
      fds[2].fd = (liveActive && connected) ? fd : -1;
      fds[2].events = POLLIN;

      int rc = poll(fds, 3, 50);
      if (rc > 0 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
        ssize_t n = read(pfd[0], tmp, sizeof(tmp));
        if (n > 0) {
          totalIn += static_cast<size_t>(n);
          buf.insert(buf.end(), tmp, tmp + n);
        } else if (n == 0) {
          break;
        }
      }
      if (!stopping && rc > 0 && (fds[1].revents & POLLIN)) {
        char line[64];
        ssize_t rn = read(STDIN_FILENO, line, sizeof(line));
        (void)rn;
        stopping = true;
        kill(pid, SIGINT);
      }

      // Start live streaming once past 350 ms tap guard and WS is warm
      if (!liveActive && !liveFailed && totalIn >= LIVE_MIN_START_BYTES && isWarm()) {
        size_t evenLen = buf.size() & ~static_cast<size_t>(1);
        if (evenLen > 0 && beginLiveInput() && sendLiveChunk(buf.data(), evenLen)) {
          liveActive = true;
          sentOff = evenLen; // keep full buf[0..buf.size()) for retry/fallback up to 15 s
        } else {
          liveFailed = true;
          closeConn(false);
        }
      } else if (liveActive) {
        size_t avail = (buf.size() - sentOff) & ~static_cast<size_t>(1);
        if (avail >= LIVE_CHUNK_BYTES) {
          if (sendLiveChunk(buf.data() + sentOff, avail)) {
            sentOff += avail;
            if (buf.size() >= FALLBACK_REC_MAX_BYTES) {
              // Wrap only past 15 s so live streaming stays unlimited while preserving retry <= 15 s
              std::vector<uint8_t> carry(buf.begin() + static_cast<ptrdiff_t>(sentOff), buf.end());
              buf.swap(carry);
              sentOff = 0;
              wrapped = true;
            }
          } else {
            liveActive = false;
            liveFailed = true;
            closeConn(false);
          }
        }
        // Drain incoming PING / inputTranscription / GoAway while user is still speaking
        if (liveActive && connected && ssl &&
            (SSL_pending(ssl) > 0 || (rc > 0 && (fds[2].revents & (POLLIN | POLLHUP | POLLERR))))) {
          uint8_t rx[512];
          int n = SSL_read(ssl, rx, sizeof(rx));
          if (n > 0) {
            pingWaiting = false;
            reader.feed(rx, static_cast<size_t>(n), onSetupData, onCtrl, this);
          } else {
            liveActive = false;
            liveFailed = true;
            closeConn(false);
          }
        }
      } else if (!liveActive && totalIn >= FALLBACK_REC_MAX_BYTES && !stopping) {
        stopping = true;
        kill(pid, SIGINT);
      }

      long ms = elapsedMs(tRec);
      if (ms - lastPrint >= 200) {
        lastPrint = ms;
        const char *mode = liveActive ? "live streaming" : "buffering";
        std::printf("\r[mic] %s %.1f s (press Enter to send)          ",
                    mode, static_cast<double>(totalIn) / 32000.0);
        std::fflush(stdout);
      }
    }
    close(pfd[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    std::printf("\r[mic] %s %.2f s (%zu bytes)                              \n",
                liveActive ? "streamed" : "captured",
                static_cast<double>(totalIn) / 32000.0, totalIn);
    std::fflush(stdout);

    if (totalIn < MIN_REC_BYTES) {
      std::printf("[mic] too short (<0.3 s), ignoring\n");
      return true;
    }

    if (liveActive) {
      if (livePlay) player.start();
      size_t tailLen = (buf.size() - sentOff) & ~static_cast<size_t>(1);
      bool ok = (tailLen == 0 || sendLiveChunk(buf.data() + sentOff, tailLen));
      turnStart = Clock::now();
      if (ok && wsSendText(ssl, "{\"realtimeInput\":{\"activityEnd\":{}}}")) {
        if (receiveAndPlay(label, "live-stream")) return true;
      }
      player.close(true);
      closeConn(false);
      if (!wrapped && !buf.empty()) {
        std::printf("[gemini] live turn failed, retrying buffered once\n");
        return runTurn(label, &buf, nullptr);
      }
      return false;
    }

    // Cold/fallback buffered path
    return runTurn(label, &buf, nullptr);
  }

  bool runTurn(const char *label, const std::vector<uint8_t> *audioPcm, const std::string *textPrompt) {
    for (int attempt = 0; attempt < 2; attempt++) {
      bool wasReused = isWarm();
      if (!ensureConnected()) return false;

      parser.resetTurn();
      if (livePlay) player.start();
      turnStart = Clock::now();

      bool sent = audioPcm ? sendAudioTurn(ssl, *audioPcm) : sendTextTurn(ssl, *textPrompt);
      if (!sent) {
        player.close(true);
        if (attempt == 0 && wasReused) {
          std::printf("[gemini] send failed on warm socket, reconnecting once\n");
          closeConn(false);
          continue;
        }
        closeConn(false);
        return false;
      }

      if (receiveAndPlay(label, wasReused ? "buffered, warm ws" : "buffered, new ws")) {
        return true;
      }
      if (totalBytes == 0 && !parser.turnComplete && wasReused && attempt == 0) {
        std::printf("[gemini] warm socket dropped before reply, reconnecting once\n");
        closeConn(false);
        continue;
      }
      return false;
    }
    return false;
  }
};

static void printUsage(const char *prog) {
  std::printf(
      "Usage: %s [--mic [max_sec] | --chat | --in file16k.wav | --text \"prompt\"] [--second \"follow-up\"]\n"
      "          [--out reply.wav] [--no-play] [--voice Puck] [--cartoon | --pitch st]\n"
      "          [--lang auto|en|tr] [--model gemini-live-1]\n"
      "1:1 simulator of Poo's serverless ESP32-S3 firmware:\n"
      "  --mic / --chat  keeps one warm WebSocket open across turns (PING/PONG, GoAway, resumption)\n"
      "                  Live-streams 16 kHz mic audio while you speak (no limit on warm WS; 15 s fallback).\n"
      "                  Enter to talk, Enter again to send, or type text, or 'q' to quit.\n"
      "Reads GEMINI_API_KEY from environment or gitignored firmware/poo/secrets.h (never printed).\n",
      prog);
}

} // namespace

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  std::string inPath, outPath, textPrompt, secondPrompt;
  LiveClient client;
  bool interactive = false;
  int micSec = 0; // 0 = unlimited when live-streaming on warm WS

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--help" || a == "-h") { printUsage(argv[0]); return 0; }
    else if (a == "--mic") {
      interactive = true;
      if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
        micSec = std::atoi(argv[++i]);
      }
    }
    else if (a == "--chat") interactive = true;
    else if (a == "--no-play") client.livePlay = false;
    else if (a == "--in" && i + 1 < argc) inPath = argv[++i];
    else if (a == "--out" && i + 1 < argc) outPath = argv[++i];
    else if (a == "--text" && i + 1 < argc) textPrompt = argv[++i];
    else if (a == "--second" && i + 1 < argc) secondPrompt = argv[++i];
    else if (a == "--voice" && i + 1 < argc) client.voice = argv[++i];
    else if (a == "--cartoon") client.pitchSemitones = 3.5f;
    else if (a == "--pitch" && i + 1 < argc) client.pitchSemitones = static_cast<float>(std::atof(argv[++i]));
    else if (a == "--lang" && i + 1 < argc) client.lang = argv[++i];
    else if (a == "--model" && i + 1 < argc) client.model = argv[++i];
    else { std::fprintf(stderr, "Unknown arg: %s\n", a.c_str()); return 1; }
  }

  if (const char *envKey = std::getenv("GEMINI_API_KEY")) client.apiKey = envKey;
  if (client.apiKey.empty()) client.apiKey = readKeyFromSecrets("firmware/poo/secrets.h");
  if (client.apiKey.empty()) {
    std::fprintf(stderr, "GEMINI_API_KEY not found in env or firmware/poo/secrets.h.\n");
    return 1;
  }
  client.saveWav = !outPath.empty();

  client.sslCtx = SSL_CTX_new(TLS_client_method());
  if (!client.sslCtx || !loadGoogleRoots(client.sslCtx)) {
    std::fprintf(stderr, "Failed to load GOOGLE_ROOTS from firmware/poo/certs.h\n");
    return 1;
  }
  SSL_CTX_set_verify(client.sslCtx, SSL_VERIFY_PEER, nullptr);

  if (!client.ensureConnected()) {
    SSL_CTX_free(client.sslCtx);
    return 1;
  }

  client.interactive = interactive;
  int exitCode = 0;
  if (interactive) {
    std::printf("\nReady! Connection stays warm across turns; mic streams live; Enter mid-reply interrupts.\n");
    int turnNo = 1;
    while (true) {
      std::string line;
      if (client.interruptNext) {
        client.interruptNext = false;
      } else {
        std::printf("\n[turn %d] Press Enter to talk, type text + Enter, or 'q' + Enter to quit: ", turnNo);
        std::fflush(stdout);

        bool gotLine = false;
        while (!gotLine) {
          client.pollIdle();
          struct pollfd pfd { STDIN_FILENO, POLLIN, 0 };
          if (poll(&pfd, 1, 100) > 0 && (pfd.revents & (POLLIN | POLLHUP))) {
            if (!std::getline(std::cin, line)) {
              line = "q";
            }
            gotLine = true;
          }
        }
      }

      if (line == "q" || line == "quit" || line == "exit") break;

      char label[24];
      std::snprintf(label, sizeof(label), "turn %d", turnNo);
      if (line.empty()) {
        client.runMicLiveTurn(label, micSec);
      } else {
        client.runTurn(label, nullptr, &line);
      }
      turnNo++;
    }
  } else {
    if (inPath.empty() && textPrompt.empty()) {
      textPrompt = "Hi Poo! Tell me one quick fun fact about dinosaurs.";
    }
    if (!inPath.empty()) {
      auto pcmIn = loadPcmOrWav(inPath);
      if (!client.runTurn("turn 1", &pcmIn, nullptr)) exitCode = 1;
    } else {
      if (!client.runTurn("turn 1", nullptr, &textPrompt)) exitCode = 1;
    }
    if (!outPath.empty() && !client.pcmAll.empty()) {
      writeWav24k(outPath, client.pcmAll);
      std::printf("[live] saved %s\n", outPath.c_str());
    }
    if (!secondPrompt.empty()) {
      if (!client.runTurn("turn 2", nullptr, &secondPrompt)) exitCode = 1;
    }
  }

  client.closeConn(false);
  SSL_CTX_free(client.sslCtx);
  return exitCode;
}
