// Host unit tests for firmware/poo/gemini_proto.h
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "gemini_proto.h"

using namespace poo_gemini;

static void collectBytes(const uint8_t *data, size_t len, void *ctx) {
  auto *out = static_cast<std::vector<uint8_t> *>(ctx);
  if (data && len) out->insert(out->end(), data, data + len);
}

struct WsCapture {
  std::vector<uint8_t> data;
  std::vector<std::pair<uint8_t, std::vector<uint8_t>>> ctrls;
  int endCount = 0;
};

static void onWsData(const uint8_t *data, size_t len, bool isEnd, void *ctx) {
  auto *cap = static_cast<WsCapture *>(ctx);
  if (data && len) cap->data.insert(cap->data.end(), data, data + len);
  if (isEnd) cap->endCount++;
}

static void onWsCtrl(uint8_t op, const uint8_t *data, size_t len, void *ctx) {
  auto *cap = static_cast<WsCapture *>(ctx);
  std::vector<uint8_t> v;
  if (data && len) v.insert(v.end(), data, data + len);
  cap->ctrls.push_back({op, std::move(v)});
}

static std::vector<uint8_t> makeServerFrame(uint8_t opcode, const std::vector<uint8_t> &payload, bool fin = true) {
  std::vector<uint8_t> f;
  f.push_back(static_cast<uint8_t>((fin ? 0x80 : 0x00) | (opcode & 0x0F)));
  size_t n = payload.size();
  if (n <= 125) {
    f.push_back(static_cast<uint8_t>(n));
  } else if (n <= 65535) {
    f.push_back(126);
    f.push_back(static_cast<uint8_t>((n >> 8) & 0xFF));
    f.push_back(static_cast<uint8_t>(n & 0xFF));
  } else {
    f.push_back(127);
    for (int i = 7; i >= 0; i--) f.push_back(static_cast<uint8_t>((n >> (i * 8)) & 0xFF));
  }
  f.insert(f.end(), payload.begin(), payload.end());
  return f;
}

static void testBase64() {
  const std::string inputs[] = {"", "a", "ab", "abc", "Hello, Poo!", std::string("\x00\x01\x02\xFE\xFF", 5)};
  for (const auto &s : inputs) {
    char enc[128] = {0};
    size_t elen = b64Encode(reinterpret_cast<const uint8_t *>(s.data()), s.size(), enc, sizeof(enc));
    assert(elen == b64EncodeLen(s.size()));

    // Feed 1 byte at a time with whitespace tolerance
    B64StreamDecoder dec;
    dec.reset();
    std::vector<uint8_t> out;
    for (size_t i = 0; i < elen; i++) {
      uint8_t c = static_cast<uint8_t>(enc[i]);
      dec.feed(&c, 1, collectBytes, &out);
      if (i % 3 == 0) {
        uint8_t sp = '\n';
        dec.feed(&sp, 1, collectBytes, &out);
      }
    }
    dec.flush(collectBytes, &out);
    assert(out.size() == s.size());
    assert(std::memcmp(out.data(), s.data(), s.size()) == 0);
  }
  std::puts("[PASS] testBase64");
}

static void testWsHeaderAndReader() {
  // 1) Header encoding sizes & masking roundtrip
  const uint8_t mask[4] = {0x12, 0x34, 0x56, 0x78};
  uint8_t hdr[14];
  assert(wsEncodeHeader(hdr, WS_OP_TEXT, 0, mask) == 6);
  assert(hdr[0] == 0x81 && hdr[1] == 0x80);
  assert(wsEncodeHeader(hdr, WS_OP_TEXT, 125, mask) == 6);
  assert(wsEncodeHeader(hdr, WS_OP_TEXT, 126, mask) == 8);
  assert((hdr[1] & 0x7F) == 126 && hdr[2] == 0x00 && hdr[3] == 126);
  assert(wsEncodeHeader(hdr, WS_OP_BINARY, 70000, mask) == 14);
  assert(hdr[0] == 0x82 && (hdr[1] & 0x7F) == 127);

  std::vector<uint8_t> maskedBuf = {'P', 'o', 'o', '!', ' ', 'H', 'i'};
  auto orig = maskedBuf;
  wsMask(maskedBuf.data(), maskedBuf.size(), mask, 0);
  assert(maskedBuf != orig);
  wsMask(maskedBuf.data(), maskedBuf.size(), mask, 0);
  assert(maskedBuf == orig);

  // 2) Reader: 7-bit, 16-bit, >65535-byte, fragmented, PING, CLOSE
  std::vector<uint8_t> p16(300, 'X');
  std::vector<uint8_t> p64(70000, 'Y');
  auto fSmall = makeServerFrame(WS_OP_BINARY, {'a', 'b', 'c'});
  auto fFrag1 = makeServerFrame(WS_OP_TEXT, {'H', 'e'}, false);
  auto fFrag2 = makeServerFrame(WS_OP_CONT, {'l', 'l', 'o'}, true);
  auto fPing = makeServerFrame(WS_OP_PING, {'p', 'i', 'n', 'g'});
  auto f16 = makeServerFrame(WS_OP_BINARY, p16);
  auto f64 = makeServerFrame(WS_OP_BINARY, p64);
  auto fClose = makeServerFrame(WS_OP_CLOSE, {0x03, 0xE8, 'b', 'y', 'e'});

  // Feed 1 byte at a time for small + fragmented + ping + close
  WsFrameReader r;
  r.reset();
  WsCapture cap;
  for (const auto *frame : {&fSmall, &fFrag1, &fPing, &fFrag2, &fClose}) {
    for (uint8_t b : *frame) r.feed(&b, 1, onWsData, onWsCtrl, &cap);
  }
  assert(!r.hasError());
  assert(cap.endCount == 2); // fSmall and fFrag1+fFrag2
  assert(std::string(cap.data.begin(), cap.data.end()) == "abcHello");
  assert(cap.ctrls.size() == 2);
  assert(cap.ctrls[0].first == WS_OP_PING);
  assert(cap.ctrls[1].first == WS_OP_CLOSE);

  // Feed 16-bit and 64-bit frames
  r.reset();
  WsCapture capBig;
  r.feed(f16.data(), f16.size(), onWsData, onWsCtrl, &capBig);
  assert(!r.hasError() && capBig.endCount == 1 && capBig.data.size() == 300);
  capBig.data.clear();
  capBig.endCount = 0;
  for (size_t i = 0; i < f64.size(); i += 1021) {
    size_t take = std::min(static_cast<size_t>(1021), f64.size() - i);
    r.feed(f64.data() + i, take, onWsData, onWsCtrl, &capBig);
  }
  assert(!r.hasError() && capBig.endCount == 1 && capBig.data.size() == 70000);
  std::puts("[PASS] testWsHeaderAndReader");
}

static void testBuildSetupJson() {
  char buf[2048];
  size_t n = buildSetupJson(buf, sizeof(buf), "gemini-live-1", "Puck", "en-US", "Hi \"Poo\"\nLine2", nullptr);
  assert(n > 0);
  std::string s(buf, n);
  assert(s.find("\"models/gemini-live-1\"") != std::string::npos);
  assert(s.find("\"voiceName\":\"Puck\"") != std::string::npos);
  assert(s.find("\"languageCode\":\"en-US\"") != std::string::npos);
  assert(s.find("\"Hi \\\"Poo\\\"\\nLine2\"") != std::string::npos);
  assert(s.find("\"disabled\":true") != std::string::npos);
  assert(s.find("\"sessionResumption\":{}") != std::string::npos);
  assert(s.find("safetySettings") == std::string::npos);
  assert(s.find("thinkingConfig") == std::string::npos);

  // With resume handle
  n = buildSetupJson(buf, sizeof(buf), "gemini-live-1", "Leda", "tr-TR", "Merhaba", "abc-handle-123");
  assert(n > 0);
  s.assign(buf, n);
  assert(s.find("\"sessionResumption\":{\"handle\":\"abc-handle-123\"}") != std::string::npos);
  assert(s.find("\"languageCode\":\"tr-TR\"") != std::string::npos);

  // Bilingual auto mode: empty langCode omits languageCode while keeping valid speechConfig
  n = buildSetupJson(buf, sizeof(buf), "gemini-live-1", "Puck", "", "Hi", nullptr);
  assert(n > 0);
  s.assign(buf, n);
  assert(s.find("\"voiceName\":\"Puck\"") != std::string::npos);
  assert(s.find("languageCode") == std::string::npos);

  // Legacy 2.5 model omits languageCode
  n = buildSetupJson(buf, sizeof(buf), "gemini-2.5-flash-native-audio-preview-12-2025", "Puck", "en-US", "Hi", nullptr);
  assert(n > 0);
  s.assign(buf, n);
  assert(s.find("languageCode") == std::string::npos);
  std::puts("[PASS] testBuildSetupJson");
}

static void testGeminiParserWithChunkSizes(size_t chunkSize) {
  std::vector<uint8_t> pcm;
  for (int i = 0; i < 64; i++) {
    int16_t v = static_cast<int16_t>(i * 313 - 9000);
    pcm.push_back(static_cast<uint8_t>(v & 0xFF));
    pcm.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  }
  char b64[256] = {0};
  b64Encode(pcm.data(), pcm.size(), b64, sizeof(b64));

  const std::string msgs[] = {
      R"({"setupComplete":{}})",
      R"({"sessionResumptionUpdate":{"newHandle":"tok_xyz_99","resumable":true}})",
      std::string(R"({"serverContent":{"modelTurn":{"parts":[{"inlineData":{"mimeType":"audio/pcm;rate=24000","data":")") +
          b64 + R"("}}]}}})",
      // data-first ordering
      std::string(R"({"serverContent":{"modelTurn":{"parts":[{"inlineData":{"data":")") +
          b64 + R"(","mimeType":"audio/pcm;rate=24000"}}]}}})",
      R"({"serverContent":{"inputTranscription":{"text":"Merhaba \u015fimdi"}}})",
      R"({"serverContent":{"outputTranscription":{"text":"H\u0131 h\u0131! Ben Poo\u2019yum."}}})",
      R"({"goAway":{"timeLeft":"10s"}})",
      R"({"serverContent":{"turnComplete":true}})",
  };

  GeminiFrameParser p;
  p.resetAll();
  std::vector<uint8_t> gotPcm;

  for (const auto &m : msgs) {
    for (size_t i = 0; i < m.size(); i += chunkSize) {
      size_t take = std::min(chunkSize, m.size() - i);
      bool isEnd = (i + take == m.size());
      p.feed(reinterpret_cast<const uint8_t *>(m.data() + i), take, isEnd, collectBytes, &gotPcm);
    }
  }

  assert(p.setupComplete);
  assert(p.turnComplete);
  assert(p.goAway);
  assert(p.hasResumption && p.resumable);
  assert(std::string(p.newHandle) == "tok_xyz_99");
  assert(std::string(p.heard) == "Merhaba şimdi");
  assert(std::string(p.reply) == "Hı hı! Ben Poo’yum.");
  assert(gotPcm.size() == pcm.size() * 2);
  assert(std::memcmp(gotPcm.data(), pcm.data(), pcm.size()) == 0);
  assert(std::memcmp(gotPcm.data() + pcm.size(), pcm.data(), pcm.size()) == 0);
}

static void testUpsampler16to24() {
  Upsampler16to24 up;
  up.reset();
  std::vector<int16_t> in(1600);
  for (size_t i = 0; i < in.size(); i++) {
    in[i] = static_cast<int16_t>(std::sin(2.0 * 3.141592653589793 * 440.0 * i / 16000.0) * 16000.0);
  }
  std::vector<int16_t> out;
  int16_t tmp[600];
  for (size_t i = 0; i < in.size(); i += 256) {
    size_t take = std::min(static_cast<size_t>(256), in.size() - i);
    size_t got = up.process(in.data() + i, take, tmp, 600);
    out.insert(out.end(), tmp, tmp + got);
  }
  // Exact 2:3 streaming ratio: 1600 -> 2399 samples mid-stream, 2400 after flush()
  assert(out.size() == 2399);
  size_t tail = up.flush(tmp, 600);
  out.insert(out.end(), tmp, tmp + tail);
  assert(out.size() == 2400);
  // Check zero crossings approximate 440 Hz over 0.1 s (44 cycles -> ~88 crossings)
  int crossings = 0;
  for (size_t i = 1; i < out.size(); i++) {
    if ((out[i - 1] < 0 && out[i] >= 0) || (out[i - 1] >= 0 && out[i] < 0)) crossings++;
  }
  assert(crossings >= 86 && crossings <= 90);
  std::puts("[PASS] testUpsampler16to24");
}

static void testSplitResumptionAndMultiTrans() {
  GeminiFrameParser p;
  p.resetAll();
  char savedHandle[256] = {0};
  int updates = 0;

  // Simulate geminiSetupDataCb/geminiTurnDataCb: only update handle on isEnd == true
  auto feedMsg = [&](const std::string &msg, size_t chunk) {
    for (size_t i = 0; i < msg.size(); i += chunk) {
      size_t take = std::min(chunk, msg.size() - i);
      bool isEnd = (i + take == msg.size());
      p.feed(reinterpret_cast<const uint8_t *>(msg.data() + i), take, isEnd, nullptr, nullptr);
      if (isEnd && p.hasResumption) {
        if (p.resumable && p.newHandle[0]) {
          std::strncpy(savedHandle, p.newHandle, sizeof(savedHandle) - 1);
          savedHandle[sizeof(savedHandle) - 1] = '\0';
        }
        p.hasResumption = false;
        updates++;
      }
    }
  };

  // Feed split across 1-byte chunks: handle must NOT be lost!
  feedMsg(R"({"sessionResumptionUpdate":{"resumable":true,"newHandle":"resume_split_ok_42"}})", 1);
  assert(updates == 1);
  assert(std::string(savedHandle) == "resume_split_ok_42");

  // Multi-frame incremental transcriptions within a single turn
  feedMsg(R"({"setupComplete":{}})", 3);
  feedMsg(R"({"serverContent":{"inputTranscription":{"text":"Hello "}}})", 5);
  feedMsg(R"({"serverContent":{"inputTranscription":{"text":"Poo!"}}})", 5);
  feedMsg(R"({"serverContent":{"outputTranscription":{"text":"Hi "}}})", 4);
  feedMsg(R"({"serverContent":{"outputTranscription":{"text":"friend!"}}})", 4);
  assert(std::string(p.heard) == "Hello Poo!");
  assert(std::string(p.reply) == "Hi friend!");

  // resetTurn clears transcripts & turn flags while preserving setupComplete
  p.resetTurn();
  assert(p.setupComplete);
  assert(p.heard[0] == '\0');
  assert(p.reply[0] == '\0');
  std::puts("[PASS] testSplitResumptionAndMultiTrans");
}

static void testRingBufferAlignmentAndWrap() {
  // Verify odd-length PCM chunks preserve 16-bit LE alignment across wrap-around
  struct RingState {
    uint8_t ring[16];
    size_t head = 12; // start near end to force wrap
    size_t filled = 0;
    uint8_t carryByte = 0;
    bool hasCarry = false;
  } rs;
  std::memset(rs.ring, 0, sizeof(rs.ring));

  auto push = [&](const uint8_t *pcm, size_t len) {
    size_t idx = 0;
    if (rs.hasCarry) {
      if (sizeof(rs.ring) - rs.filled >= 2) {
        size_t pos = (rs.head + rs.filled) % sizeof(rs.ring);
        rs.ring[pos] = rs.carryByte;
        rs.ring[(pos + 1) % sizeof(rs.ring)] = pcm[0];
        rs.filled += 2;
      }
      rs.hasCarry = false;
      idx = 1;
    }
    size_t rem = len - idx;
    if (rem & 1) {
      rs.carryByte = pcm[len - 1];
      rs.hasCarry = true;
      rem--;
    }
    size_t avail = sizeof(rs.ring) - rs.filled;
    size_t take = std::min(rem, avail & ~static_cast<size_t>(1));
    if (take > 0) {
      size_t pos = (rs.head + rs.filled) % sizeof(rs.ring);
      size_t first = std::min(take, sizeof(rs.ring) - pos);
      std::memcpy(rs.ring + pos, pcm + idx, first);
      if (take > first) std::memcpy(rs.ring, pcm + idx + first, take - first);
      rs.filled += take;
    }
  };

  const uint8_t src[] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
  push(src, 3);     // odd chunk
  push(src + 3, 2); // crosses sample boundary
  push(src + 5, 3); // ends even
  assert(rs.filled == 8 && !rs.hasCarry);
  for (size_t i = 0; i < 8; i++) {
    assert(rs.ring[(rs.head + i) % sizeof(rs.ring)] == src[i]);
  }
  std::puts("[PASS] testRingBufferAlignmentAndWrap");
}

static void testPitchShifter() {
  // 1) 0 semitones is a bit-exact passthrough
  PitchShifter ps;
  ps.reset();
  ps.setSemitones(0.0f);
  std::vector<int16_t> orig = {-12000, -500, 0, 1234, 18000, -32768, 32767};
  std::vector<int16_t> copy = orig;
  ps.process(copy.data(), copy.size());
  assert(copy == orig);

  // 2) +3.5 semitones raises a 440 Hz sine wave at 24 kHz to ~538.6 Hz (preserving length)
  ps.reset();
  ps.setSemitones(3.5f);
  const size_t N = 12000; // 0.5 s at 24 kHz
  std::vector<int16_t> sig(N);
  for (size_t i = 0; i < N; i++) {
    sig[i] = static_cast<int16_t>(std::sin(2.0 * 3.141592653589793 * 440.0 * i / 24000.0) * 16000.0);
  }
  ps.process(sig.data(), sig.size());
  // Measure zero crossings over second half (0.25 s) after delay-line warmup:
  // expected ~538.6 Hz * 0.25 s * 2 = ~269 crossings (vs ~220 at 440 Hz)
  int crossings = 0;
  for (size_t i = N / 2 + 1; i < N; i++) {
    if ((sig[i - 1] < 0 && sig[i] >= 0) || (sig[i - 1] >= 0 && sig[i] < 0)) crossings++;
  }
  assert(crossings >= 250 && crossings <= 290);
  std::puts("[PASS] testPitchShifter");
}

int main() {
  testBase64();
  testWsHeaderAndReader();
  testBuildSetupJson();
  testGeminiParserWithChunkSizes(1);
  testGeminiParserWithChunkSizes(7);
  testGeminiParserWithChunkSizes(4096);
  std::puts("[PASS] testGeminiParserWithChunkSizes (1, 7, 4096)");
  testSplitResumptionAndMultiTrans();
  testRingBufferAlignmentAndWrap();
  testUpsampler16to24();
  testPitchShifter();
  std::puts("ALL TESTS PASSED");
  return 0;
}
