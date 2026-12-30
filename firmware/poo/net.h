// net.h — Poo's networking: known Wi-Fi networks, the setup page, reaching the server.
//
// At startup Poo scans the air and joins the strongest known network (the optional built-in one
// from secrets.h plus the ones added through setup). If none is around, or none will connect, Poo
// opens its own network (SETUP_AP_NAME, password SETUP_PASS): scan the QR on the screen with a
// phone, pick a network on the page that opens and type its password. If that works the network
// is saved (at most 5) and Poo joins it by itself next time. Five quick taps on the screen within
// 3 s open/close setup. While in setup with no phone connected Poo rescans now and then, and
// leaves setup when a known network shows up.
//
// Server (POO_GEMINI_LIVE == 0): on the built-in home network (WIFI_SSID) and with SERVER_LAN_IP
// set, Poo talks to the server directly over the LAN (http://SERVER_LAN_IP:SERVER_LAN_PORT).
// Everywhere else it uses https://SERVER_HOST SERVER_PREFIX (roots in certs.h).
// Serverless (POO_GEMINI_LIVE == 1): once connected to Wi-Fi, Poo connects directly to the Gemini
// Live API (generativelanguage.googleapis.com) via gemini_live.h — no backend server needed.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include "qrcode.h"
#include "config.h"
#include "lang.h"
#if POO_GEMINI_LIVE
#include "persona.h"

#ifndef GEMINI_LANG_CODE
#define GEMINI_LANG_CODE GEMINI_DEFAULT_LANG_CODE
#endif

// ---------------------------------------------------------------- runtime Gemini config (NVS "poo-cfg")
static const char *CFG_NAMESPACE = "poo-cfg";
static char cfgGeminiKey[128] = GEMINI_API_KEY;
static char cfgGeminiVoice[64] = GEMINI_VOICE;
static char cfgGeminiLang[16] = GEMINI_LANG_CODE;
static char cfgGeminiModel[64] = GEMINI_MODEL;
static float cfgGeminiPitch = GEMINI_CARTOON_PITCH;
static bool cfgKeyFromNvs = false;
static volatile bool geminiReconnectRequest = false;

static void copyStr(char *dst, size_t cap, const char *src) {
  if (!cap) return;
  strncpy(dst, src ? src : "", cap - 1);
  dst[cap - 1] = '\0';
}

static void loadGeminiConfig() {
  copyStr(cfgGeminiKey, sizeof(cfgGeminiKey), GEMINI_API_KEY);
  copyStr(cfgGeminiVoice, sizeof(cfgGeminiVoice), GEMINI_VOICE);
  copyStr(cfgGeminiLang, sizeof(cfgGeminiLang), GEMINI_LANG_CODE);
  copyStr(cfgGeminiModel, sizeof(cfgGeminiModel), GEMINI_MODEL);
  cfgGeminiPitch = GEMINI_CARTOON_PITCH;
  cfgKeyFromNvs = false;

  Preferences p;
  if (!p.begin(CFG_NAMESPACE, true)) return;
  String k = p.getString("key", "");
  String v = p.getString("voice", "");
  String l = p.getString("lang", "__unset__");
  String m = p.getString("model", "");
  if (p.isKey("pitch")) cfgGeminiPitch = p.getFloat("pitch", GEMINI_CARTOON_PITCH);
  p.end();
  if (k.length()) { copyStr(cfgGeminiKey, sizeof(cfgGeminiKey), k.c_str()); cfgKeyFromNvs = true; }
  if (v.length()) copyStr(cfgGeminiVoice, sizeof(cfgGeminiVoice), v.c_str());
  if (l != "__unset__") copyStr(cfgGeminiLang, sizeof(cfgGeminiLang), l.c_str());
  if (m.length()) copyStr(cfgGeminiModel, sizeof(cfgGeminiModel), m.c_str());
  Serial.printf("[cfg] voice=%s lang=%s model=%s pitch=+%.1f key=%s\n",
                cfgGeminiVoice, cfgGeminiLang[0] ? cfgGeminiLang : "auto",
                cfgGeminiModel, cfgGeminiPitch,
                cfgKeyFromNvs ? "nvs" : (cfgGeminiKey[0] ? "builtin" : "missing"));
}

static void saveGeminiConfig(const String &voice, const String &lang, const String &model, const String &key, float pitch) {
  Preferences p;
  p.begin(CFG_NAMESPACE, false);
  if (voice.length()) p.putString("voice", voice);
  p.putString("lang", lang);
  if (model.length()) p.putString("model", model);
  if (key.length()) p.putString("key", key);
  if (pitch < 0.0f) pitch = 0.0f;
  if (pitch > 12.0f) pitch = 12.0f;
  p.putFloat("pitch", pitch);
  p.end();
  loadGeminiConfig();
  geminiReconnectRequest = true;
}
#else
#include <NetworkClientSecure.h>
#include "certs.h"
#endif

enum NetMode : uint8_t { NET_SEARCHING, NET_CONNECTING, NET_CONNECTED, NET_SETUP };
static volatile NetMode netMode = NET_SEARCHING;
static volatile bool wifiUp = false;
#if !POO_GEMINI_LIVE
static volatile bool atHome = false;           // on the built-in home network: use the LAN server
#endif
static char netText[40] = TXT_WIFI_SEARCHING;  // the line under the face
static char setupText[40] = "";                // bottom line of the setup screen
static volatile int8_t soundRequest = 0;       // ask the audio task for a sound: 1 happy, -1 sad, 2 setup opened
#if POO_GEMINI_LIVE
static volatile bool geminiWarmupRequest = false;  // on the first connection, pre-warm the Gemini Live WebSocket
#else
static volatile bool selfTestRequest = false;  // on the first connection, try the server over the internet once
#endif
static volatile bool setupToggleRequest = false;   // 5 taps: open/close setup

static WiFiServer audioPort(7000);             // plays audio pushed over the network (16 kHz or 24 kHz PCM)
static volatile bool audioPortOpen = false;

// ---------------------------------------------------------------- known networks (NVS)
static const char *NVS_NAMESPACE = "poo-wifi";  // keys: n (count), s0..s4 (SSID), p0..p4 (password), nohome
static const int MAX_SAVED = 5;
struct WifiNet { String ssid, pass; };
static WifiNet knownNets[MAX_SAVED + 1];
static int knownCount = 0;
static bool homeHidden = false;                // after a factory reset the built-in home network is forgotten too

static String nvsKey(char kind, int i) { return String(kind) + i; }

// The first (Turkish) firmware kept the same data under the namespace "aglar", with the flag key "evyok".
// Move it over once, so updating the firmware does not forget networks set up through the portal.
static void migrateLegacyStorage() {
  static const char *LEGACY_NAMESPACE = "aglar";
  Preferences old;
  if (!old.begin(LEGACY_NAMESPACE, true)) return;  // nothing was ever stored there
  int n = min((int)old.getUChar("n", 0), MAX_SAVED);
  bool noHome = old.getBool("evyok", false);
  WifiNet nets[MAX_SAVED];
  for (int i = 0; i < n; i++) nets[i] = {old.getString(nvsKey('s', i).c_str(), ""), old.getString(nvsKey('p', i).c_str(), "")};
  old.end();
  if (!n && !noHome) return;
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  if (!p.isKey("n") && !p.isKey("nohome")) {      // never overwrite data the new firmware already saved
    for (int i = 0; i < n; i++) {
      p.putString(nvsKey('s', i).c_str(), nets[i].ssid);
      p.putString(nvsKey('p', i).c_str(), nets[i].pass);
    }
    p.putUChar("n", n);
    if (noHome) p.putBool("nohome", true);
    Serial.printf("[net] moved %d saved networks from the old storage\n", n);
  }
  p.end();
  old.begin(LEGACY_NAMESPACE, false);
  old.clear();
  old.end();
}

static void loadKnownNetworks() {
  knownCount = 0;
  homeHidden = false;
  Preferences p;
  if (p.begin(NVS_NAMESPACE, true)) {
    homeHidden = p.getBool("nohome", false);
    int n = min((int)p.getUChar("n", 0), MAX_SAVED);
    for (int i = 0; i < n; i++) {
      String s = p.getString(nvsKey('s', i).c_str(), "");
      if (s.length()) knownNets[knownCount++] = {s, p.getString(nvsKey('p', i).c_str(), "")};
    }
    p.end();
  }
#ifdef WIFI_SSID
  bool homeSaved = false;                      // add the built-in home network unless it is already saved
  for (int i = 0; i < knownCount; i++) homeSaved |= knownNets[i].ssid == WIFI_SSID;
  if (!homeSaved && !homeHidden) knownNets[knownCount++] = {WIFI_SSID, WIFI_PASS};
#endif
}

// Factory reset: forget the saved networks and the built-in home network, restart: Poo comes up in setup.
static void factoryReset() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  p.clear();
  p.putBool("nohome", true);
  p.end();
#if POO_GEMINI_LIVE
  Preferences c;
  c.begin(CFG_NAMESPACE, false);
  c.clear();
  c.end();
  Serial.println("[net] factory reset: networks and Gemini config forgotten, restarting");
#else
  Serial.println("[net] factory reset: networks forgotten, restarting");
#endif
  delay(300);
  ESP.restart();
}

// If setup is closed half-way (5 taps), the built-in home network comes back: Poo must not end up offline.
static void restoreHomeNetwork() {
  if (!homeHidden) return;
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  p.remove("nohome");
  p.end();
  loadKnownNetworks();
  Serial.println("[net] setup closed: built-in home network is known again");
}

// Newest first; a known name gets its password updated; beyond 5 the oldest one goes.
static void saveNetwork(const String &ssid, const String &pass) {
  WifiNet fresh[MAX_SAVED];
  int n = 0;
  fresh[n++] = {ssid, pass};
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  int old = min((int)p.getUChar("n", 0), MAX_SAVED);
  for (int i = 0; i < old && n < MAX_SAVED; i++) {
    String s = p.getString(nvsKey('s', i).c_str(), "");
    if (s.length() && s != ssid) fresh[n++] = {s, p.getString(nvsKey('p', i).c_str(), "")};
  }
  for (int i = 0; i < n; i++) {
    p.putString(nvsKey('s', i).c_str(), fresh[i].ssid);
    p.putString(nvsKey('p', i).c_str(), fresh[i].pass);
  }
  p.putUChar("n", n);
  p.end();
  loadKnownNetworks();
  Serial.printf("[net] saved %s (%d saved networks)\n", ssid.c_str(), n);
}

// ---------------------------------------------------------------- scanning
static const int MAX_SEEN = 20;
static String seenSsid[MAX_SEEN];              // networks around, strongest first, no duplicates
static int8_t seenRssi[MAX_SEEN];
static bool seenLocked[MAX_SEEN];
static int seenCount = 0;
static int candidates[MAX_SAVED + 1];          // known networks seen around (index into knownNets), strongest first
static int candidateCount = 0, candidateIdx = 0;
static bool scanning = false;
static uint32_t scanStart = 0;

static void processScan(int n) {
  seenCount = 0;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    int j = 0;
    while (j < seenCount && seenSsid[j] != s) j++;
    if (j < seenCount) { seenRssi[j] = max(seenRssi[j], (int8_t)WiFi.RSSI(i)); continue; }
    if (seenCount == MAX_SEEN) continue;
    seenSsid[seenCount] = s;
    seenRssi[seenCount] = WiFi.RSSI(i);
    seenLocked[seenCount] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    seenCount++;
  }
  WiFi.scanDelete();
  for (int a = 1; a < seenCount; a++)
    for (int b = a; b > 0 && seenRssi[b] > seenRssi[b - 1]; b--) {
      std::swap(seenSsid[b], seenSsid[b - 1]);
      std::swap(seenRssi[b], seenRssi[b - 1]);
      std::swap(seenLocked[b], seenLocked[b - 1]);
    }
  candidateCount = 0;
  for (int j = 0; j < seenCount; j++)
    for (int k = 0; k < knownCount; k++)
      if (knownNets[k].ssid == seenSsid[j]) candidates[candidateCount++] = k;
  Serial.printf("[net] %d networks seen, %d known\n", seenCount, candidateCount);
}

static void startScan(uint32_t now) {
  WiFi.scanNetworks(true);
  scanning = true;
  scanStart = now;
}

// If the scan has finished, processes its result and returns true; false while it is still running.
static bool scanDone(uint32_t now, bool &ok) {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING && now - scanStart < 10000) return false;
  scanning = false;
  ok = n >= 0;
  if (ok) processScan(n);
  else WiFi.scanDelete();
  return true;
}

// ---------------------------------------------------------------- setup page
static DNSServer dns;
static WebServer web(80);
static bool webRoutesAdded = false;
static String formSsid, formPass;              // network sent from the page
static bool formPending = false;               // start connecting a little later so the reply reaches the phone
static uint32_t formAt = 0, formTryStart = 0, lastSetupScan = 0;

static uint8_t qrBit[41][41];                  // QR modules (up to version 6)
static int qrN = 0;

static void qrCapture(esp_qrcode_handle_t q) {
  qrN = min(esp_qrcode_get_size(q), 41);
  for (int y = 0; y < qrN; y++)
    for (int x = 0; x < qrN; x++) qrBit[y][x] = esp_qrcode_get_module(q, x, y);
}

static void makeQr() {
  char t[96];
  snprintf(t, sizeof t, "WIFI:T:WPA;S:%s;P:%s;;", SETUP_AP_NAME, SETUP_PASS);   // a phone camera reads it and joins
  esp_qrcode_config_t cfg = {};
  cfg.display_func = qrCapture;
  cfg.max_qrcode_version = 6;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  if (esp_qrcode_generate(&cfg, t) != ESP_OK) qrN = 0;
}

static String htmlEscape(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o += c;
    }
  }
  return o;
}

static const char PAGE_HEAD[] = "<!doctype html><html lang=" HTML_LANG "><meta charset=utf-8>" R"(
<meta name=viewport content="width=device-width,initial-scale=1"><title>Poo Wi-Fi</title>
<style>body{font-family:system-ui,sans-serif;background:#7a4a26;color:#fff;margin:0 auto;padding:18px;max-width:460px}
h1{font-size:22px}.k{background:#fff;color:#222;border-radius:14px;padding:14px;margin:14px 0}
label{display:block;padding:9px 2px;border-bottom:1px solid #eee}small{color:#777;float:right}
input[type=text],input[type=password],select{width:100%;box-sizing:border-box;font-size:17px;padding:10px;margin:6px 0 10px;border:1px solid #bbb;border-radius:8px;background:#fff}
button{width:100%;font-size:18px;padding:12px;border:0;border-radius:10px;background:#5adc6e;color:#123;font-weight:600}
a{color:#ffe7b0}</style>)";

static void sendPage(int code, const String &body) {
  web.send(code, "text/html; charset=utf-8", String(PAGE_HEAD) + body);
}

static void pageRoot() {
  String h = "<h1>" PG_ROOT_TITLE "</h1><form method=post action=/save><div class=k><b>" PG_CHOOSE_NETWORK "</b>";
  for (int i = 0; i < seenCount; i++) {
    int r = seenRssi[i];
    const char *bar = r >= -55 ? "▂▄▆█" : r >= -67 ? "▂▄▆" : r >= -78 ? "▂▄" : "▂";
    h += "<label><input type=radio name=s value=\"" + htmlEscape(seenSsid[i]) + "\"" + (i == 0 ? " checked" : "") + "> " +
         htmlEscape(seenSsid[i]) + "<small>" + (seenLocked[i] ? "🔒 " : "") + bar + "</small></label>";
  }
  if (!seenCount) h += "<p>" PG_NO_NETWORKS "</p>";
  h += "<label>" PG_TYPE_NAME "<input type=text name=s2 autocapitalize=none autocorrect=off></label>"
       "<b>" PG_PASSWORD "</b><input type=password name=p id=p autocapitalize=none autocorrect=off autocomplete=off>"
       "<label style='border:0'><input type=checkbox onclick=\"p.type=this.checked?'text':'password'\"> " PG_SHOW_PASSWORD "</label>"
       "<button>" PG_CONNECT "</button></div></form><p><a href=/scan>" PG_RESCAN "</a></p>"
       "<p>" PG_REMEMBERS "</p>";

#if POO_GEMINI_LIVE
  struct VoicePreset { const char *id; const char *label; };
  static const VoicePreset PRESETS[] = {
      // Playful / bright / kids-friendly picks first
      {"Puck",                 "Puck — upbeat, cheerful"},
      {"Leda",                 "Leda — youthful, energetic, high"},
      {"Laomedeia",            "Laomedeia — upbeat, high pitch"},
      {"Zephyr",               "Zephyr — bright, high pitch"},
      {"Vindemiatrix",         "Vindemiatrix — gentle (kids)"},
      {"Fenrir",               "Fenrir — excitable, high energy"},
      {"Autonoe",              "Autonoe — bright, enthusiastic"},
      {"Aoede",                "Aoede — breezy, light"},
      {"Sadachbia",            "Sadachbia — lively, animated"},
      {"Achernar",             "Achernar — soft, high pitch"},
      {"Sulafat",              "Sulafat — warm, inviting"},
      {"Callirrhoe",           "Callirrhoe — easy-going, casual"},
      // Turkish native extended presets
      {"tr-tr-tutor-1",        "tr-tr-tutor-1 — Turkish warm/energetic"},
      {"tr-tr-storyteller-1",  "tr-tr-storyteller-1 — Turkish storyteller"},
      // Remaining standard Gemini named voices
      {"Achird",               "Achird — friendly, warm"},
      {"Algenib",              "Algenib — gravelly, low"},
      {"Algieba",              "Algieba — smooth, relaxed"},
      {"Alnilam",              "Alnilam — firm, direct"},
      {"Charon",               "Charon — informative, steady"},
      {"Despina",              "Despina — smooth, mellow"},
      {"Enceladus",            "Enceladus — breathy, soft"},
      {"Erinome",              "Erinome — clear, articulate"},
      {"Gacrux",               "Gacrux — mature, authoritative"},
      {"Iapetus",              "Iapetus — clear, crisp"},
      {"Kore",                 "Kore — firm, direct"},
      {"Orus",                 "Orus — firm, serious"},
      {"Pulcherrima",          "Pulcherrima — confident, direct"},
      {"Rasalgethi",           "Rasalgethi — informative, measured"},
      {"Sadaltager",           "Sadaltager — knowledgeable, steady"},
      {"Schedar",              "Schedar — even, balanced"},
      {"Umbriel",              "Umbriel — easy-going, low"},
      {"Zubenelgenubi",        "Zubenelgenubi — casual, laid-back"},
  };
  bool inPresets = false;
  h += "<form method=post action=/gemini><div class=k><b>" PG_GEMINI_TITLE "</b>"
       "<label style='border:0;padding-top:10px'>" PG_VOICE_LABEL "<select name=v>";
  for (const auto &pv : PRESETS) {
    bool sel = (strcasecmp(cfgGeminiVoice, pv.id) == 0);
    if (sel) inPresets = true;
    h += String("<option value=\"") + pv.id + "\"" + (sel ? " selected" : "") + ">" + pv.label + "</option>";
  }
  h += "</select></label>"
       "<label style='border:0'>" PG_VOICE_CUSTOM "<input type=text name=v2 maxlength=63 placeholder=\"e.g. tr-tr-tutor-1, en-us-storyteller-1\" value=\"" +
       (inPresets ? String("") : htmlEscape(String(cfgGeminiVoice))) + "\" autocapitalize=none autocorrect=off></label>"
       "<label style='border:0'>" PG_CARTOON_LABEL "<select name=c>"
       "<option value=\"0\"" + String(cfgGeminiPitch < 0.5f ? " selected" : "") + ">" PG_CARTOON_OFF "</option>"
       "<option value=\"2.0\"" + String(cfgGeminiPitch >= 0.5f && cfgGeminiPitch < 2.75f ? " selected" : "") + ">" PG_CARTOON_LIGHT "</option>"
       "<option value=\"3.5\"" + String(cfgGeminiPitch >= 2.75f && cfgGeminiPitch < 4.25f ? " selected" : "") + ">" PG_CARTOON_MED "</option>"
       "<option value=\"5.0\"" + String(cfgGeminiPitch >= 4.25f ? " selected" : "") + ">" PG_CARTOON_HIGH "</option>"
       "</select></label>"
       "<label style='border:0'>" PG_LANG_LABEL "<select name=l>"
       "<option value=\"\"" + String(cfgGeminiLang[0] == '\0' ? " selected" : "") + ">" PG_LANG_AUTO "</option>"
       "<option value=\"en-US\"" + String(strcmp(cfgGeminiLang, "en-US") == 0 ? " selected" : "") + ">" PG_LANG_EN "</option>"
       "<option value=\"tr-TR\"" + String(strcmp(cfgGeminiLang, "tr-TR") == 0 ? " selected" : "") + ">" PG_LANG_TR "</option>"
       "</select></label>"
       "<label style='border:0'>" PG_MODEL_LABEL "<input type=text name=m value=\"" + htmlEscape(String(cfgGeminiModel)) +
       "\" autocapitalize=none autocorrect=off></label>"
       "<label style='border:0'>" PG_APIKEY_LABEL " <small>(" +
       (cfgKeyFromNvs ? PG_KEY_SAVED : (cfgGeminiKey[0] ? PG_KEY_BUILTIN : PG_KEY_MISSING)) +
       ")</small><input type=password name=k placeholder=\"" PG_APIKEY_HINT "\" autocapitalize=none autocorrect=off autocomplete=off></label>"
       "<button>" PG_SAVE_GEMINI "</button></div></form>";
#endif
  sendPage(200, h);
}

#if POO_GEMINI_LIVE
static void pageGemini() {
  String v = web.arg("v2");
  v.trim();
  if (!v.length()) { v = web.arg("v"); v.trim(); }
  if (v.length() > 63) v = v.substring(0, 63);
  String l = web.arg("l");
  l.trim();
  String m = web.arg("m");
  m.trim();
  String k = web.arg("k");
  k.trim();
  float c = web.arg("c").toFloat();
  saveGeminiConfig(v, l, m, k, c);
  soundRequest = 1;
  sendPage(200, "<h1>" PG_SAVED_TITLE "</h1><div class=k><p>" PG_SAVED_TEXT "</p></div><p><a href=/>" PG_GO_BACK "</a></p>");
}
#endif

static void pageSave() {
  String s = web.arg("s2");
  s.trim();
  if (!s.length()) s = web.arg("s");
  String p = web.arg("p");
  if (!s.length() || s.length() > 32 || p.length() > 63 || (p.length() > 0 && p.length() < 8)) {
    sendPage(400, "<h1>" PG_ERROR_TITLE "</h1><p>" PG_ERROR_TEXT "</p>"
                  "<p><a href=/>" PG_GO_BACK "</a></p>");
    return;
  }
  formSsid = s;
  formPass = p;
  formPending = true;
  formAt = millis();
  sendPage(200, "<h1>" PG_TRYING_TITLE "</h1><div class=k><p>" PG_TRYING_BEFORE + htmlEscape(s) +
                PG_TRYING_AFTER "</p><p>" PG_TRYING_OK "</p><p>" PG_TRYING_FAIL "</p></div>");
}

static void pageScan() {
  int n = WiFi.scanNetworks();                 // takes 2-3 s
  if (n >= 0) processScan(n);
  web.sendHeader("Location", "/", true);
  web.send(302, "text/plain", "");
}

static void pageNotFound() {                   // phones' "is there internet?" checks end up here
  web.sendHeader("Location", "http://192.168.4.1/", true);
  web.send(302, "text/plain", "");
}

static void openSetup(const char *reason, uint32_t now) {
  Serial.printf("[net] opening setup (%s): network %s\n", reason, SETUP_AP_NAME);
  if (scanning) { WiFi.scanDelete(); scanning = false; }
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(SETUP_AP_NAME, SETUP_PASS);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  if (!webRoutesAdded) {
    web.on("/", HTTP_GET, pageRoot);
    web.on("/save", HTTP_POST, pageSave);
#if POO_GEMINI_LIVE
    web.on("/gemini", HTTP_POST, pageGemini);
#endif
    web.on("/scan", HTTP_GET, pageScan);
    web.onNotFound(pageNotFound);
    webRoutesAdded = true;
  }
  web.begin();
  makeQr();
  wifiUp = false;
  netMode = NET_SETUP;
  formPending = false;
  formTryStart = 0;
  lastSetupScan = now;
  setupText[0] = 0;
  snprintf(netText, sizeof netText, TXT_WIFI_SETUP);
  soundRequest = 2;
}

static void closeSetup() {
  web.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  Serial.println("[net] setup closed");
}

// ---------------------------------------------------------------- connecting
static uint32_t connectStart = 0, lostSince = 0;
#if POO_GEMINI_LIVE
static bool otaStarted = false, warmupDone = false;

static void updateNetText() {
  snprintf(netText, sizeof netText, "%s", WiFi.localIP().toString().c_str());
}
#else
static bool otaStarted = false, selfTestDone = false;

static void updateNetText() {
  if (atHome) snprintf(netText, sizeof netText, "%s", WiFi.localIP().toString().c_str());
  else snprintf(netText, sizeof netText, "%.30s", WiFi.SSID().c_str());
}
#endif

static void connectTo(int k, uint32_t now) {
  const WifiNet &a = knownNets[k];
  WiFi.begin(a.ssid.c_str(), a.pass.length() ? a.pass.c_str() : nullptr);
  netMode = NET_CONNECTING;
  connectStart = now;
  snprintf(netText, sizeof netText, TXT_WIFI_CONNECTING, a.ssid.c_str());
  Serial.printf("[net] connecting to %s\n", a.ssid.c_str());
}

static void onConnected() {
  netMode = NET_CONNECTED;
  wifiUp = true;
  lostSince = 0;
#if !POO_GEMINI_LIVE
#ifdef WIFI_SSID
  atHome = WiFi.SSID() == WIFI_SSID;
#else
  atHome = false;
#endif
#endif
  updateNetText();
#if POO_GEMINI_LIVE
  Serial.printf("[net] connected: %s, IP %s, signal %d dBm, channel %d\n", WiFi.SSID().c_str(),
                WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), (int)WiFi.channel());
#else
  Serial.printf("[net] connected: %s, IP %s, signal %d dBm, channel %d%s\n", WiFi.SSID().c_str(),
                WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), (int)WiFi.channel(), atHome ? " (home)" : "");
#endif
  if (!otaStarted) {
    ArduinoOTA.setHostname("poo");
    ArduinoOTA.setPassword(OTA_PASS);
    ArduinoOTA.onStart([]() { Serial.println("[ota] new firmware coming in"); });
    ArduinoOTA.onEnd([]() { Serial.println("[ota] done, restarting"); });
    ArduinoOTA.begin();
    otaStarted = true;
    Serial.println("[ota] over-the-air updates enabled (poo.local)");
  }
  if (!audioPortOpen) {
    audioPort.begin();
    audioPort.setNoDelay(true);
    audioPortOpen = true;
    Serial.println("[net] audio port open: 7000");
  }
#if POO_GEMINI_LIVE
  if (!warmupDone) { warmupDone = true; geminiWarmupRequest = true; }
#else
  if (!selfTestDone) { selfTestDone = true; selfTestRequest = true; }
#endif
}

static void netBegin() {
  WiFi.persistent(false);                      // we keep the networks ourselves (NVS_NAMESPACE)
  WiFi.setHostname("poo");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);                        // no power saving: keeps audio latency low
  migrateLegacyStorage();
  loadKnownNetworks();
#if POO_GEMINI_LIVE
  loadGeminiConfig();
#endif
  Serial.printf("[net] %d known networks; scanning\n", knownCount);
}

// Called from loop() on every pass; never blocks for long (except "scan again" on the setup page).
static void netLoop(uint32_t now) {
  if (otaStarted) ArduinoOTA.handle();
  if (setupToggleRequest) {
    setupToggleRequest = false;
    if (netMode == NET_SETUP) { closeSetup(); restoreHomeNetwork(); netMode = NET_SEARCHING; snprintf(netText, sizeof netText, TXT_WIFI_SEARCHING); }
    else openSetup("5 taps", now);
    return;
  }
  bool ok;
  switch (netMode) {
    case NET_SEARCHING:
      if (!scanning) { startScan(now); break; }
      if (!scanDone(now, ok)) break;
      if (!ok) { Serial.println("[net] scan failed, retrying"); break; }
      if (!candidateCount) { openSetup("no known network", now); break; }
      candidateIdx = 0;
      connectTo(candidates[0], now);
      break;

    case NET_CONNECTING: {
      wl_status_t st = WiFi.status();
      if (st == WL_CONNECTED) { onConnected(); break; }
      bool failed = (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) && now - connectStart > 1500;
      if (!failed && now - connectStart < 12000) break;
      Serial.printf("[net] %s failed (status %d)\n", knownNets[candidates[candidateIdx]].ssid.c_str(), (int)st);
      WiFi.disconnect();
      if (++candidateIdx < candidateCount) connectTo(candidates[candidateIdx], now);
      else openSetup("could not join any known network", now);
      break;
    }

    case NET_CONNECTED: {
      bool up = WiFi.status() == WL_CONNECTED;
      if (up && !wifiUp) {
        wifiUp = true;
        lostSince = 0;
        updateNetText();
        Serial.println("[net] reconnected");
      } else if (!up && wifiUp) {
        wifiUp = false;
        lostSince = now;
        snprintf(netText, sizeof netText, TXT_WIFI_LOST);
        Serial.println("[net] connection lost, retrying");
      } else if (!up && now - lostSince > 30000) {   // moved somewhere else or the router is gone: search again
        Serial.println("[net] not back after 30 s, scanning again");
        WiFi.disconnect();
        netMode = NET_SEARCHING;
        snprintf(netText, sizeof netText, TXT_WIFI_SEARCHING);
      }
      break;
    }

    case NET_SETUP:
      dns.processNextRequest();
      web.handleClient();
      if (formPending && now - formAt > 800) {
        formPending = false;
        WiFi.disconnect();
        WiFi.begin(formSsid.c_str(), formPass.length() ? formPass.c_str() : nullptr);
        formTryStart = now;
        snprintf(setupText, sizeof setupText, TXT_SETUP_TRYING, formSsid.c_str());
        Serial.printf("[net] setup: trying %s\n", formSsid.c_str());
      }
      if (formTryStart) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
          formTryStart = 0;
          saveNetwork(formSsid, formPass);
          closeSetup();
          soundRequest = 1;
          onConnected();
        } else if (now - formTryStart > 15000 || ((st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) && now - formTryStart > 3000)) {
          Serial.printf("[net] setup: %s failed (status %d)\n", formSsid.c_str(), (int)st);
          WiFi.disconnect();
          formTryStart = 0;
          snprintf(setupText, sizeof setupText, TXT_SETUP_FAILED);
          soundRequest = -1;
        }
        break;
      }
      // With no phone connected, rescan now and then: if a known network shows up (the router came
      // up late, we got back home), leave setup.
      if (scanning) {
        if (!scanDone(now, ok)) break;
        if (ok && candidateCount && WiFi.softAPgetStationNum() == 0) {
          closeSetup();
          candidateIdx = 0;
          connectTo(candidates[0], now);
        }
      } else if (now - lastSetupScan > 90000 && WiFi.softAPgetStationNum() == 0) {
        lastSetupScan = now;
        startScan(now);
      }
      break;
  }
}

#if !POO_GEMINI_LIVE
// ---------------------------------------------------------------- server
static WiFiClient plainClient;
static NetworkClientSecure tlsClient;

static bool connectTls() {
  tlsClient.setCACert(LETSENCRYPT_ROOTS);
  tlsClient.setHandshakeTimeout(12);
  uint32_t t0 = millis();
  if (tlsClient.connect(SERVER_HOST, 443, 8000)) {
    tlsClient.setNoDelay(true);
    Serial.printf("[server] https connected (%lu ms)\n", (unsigned long)(millis() - t0));
    return true;
  }
  char e[100];
  tlsClient.lastError(e, sizeof e);
  Serial.printf("[server] https failed: %s\n", e);
  return false;
}

// At home (with SERVER_LAN_IP set) connects to the server directly over the LAN; otherwise (or if
// the LAN server can't be reached) over the internet with HTTPS.
// host: value for the Host header, prefix: start of the path ("" or SERVER_PREFIX). Called from the audio task.
static Client *connectServer(const char **host, const char **prefix) {
  if (!wifiUp) return nullptr;
#ifdef SERVER_LAN_IP
  if (atHome) {
    IPAddress lanIp;
    if (lanIp.fromString(SERVER_LAN_IP) && plainClient.connect(lanIp, SERVER_LAN_PORT, 1500)) {
      plainClient.setNoDelay(true);
      *host = "poo";
      *prefix = "";
      return &plainClient;
    }
    Serial.println("[server] LAN server unreachable, trying over the internet");
  }
#endif
  if (!connectTls()) return nullptr;
  *host = SERVER_HOST;
  *prefix = SERVER_PREFIX;
  return &tlsClient;
}

// Once, on the first connection: can the server be reached over the internet? (Result goes to the
// serial port and the server log.)
static void internetSelfTest() {
  if (!wifiUp || !connectTls()) return;
  tlsClient.printf("GET %s/status HTTP/1.0\r\nHost: %s\r\nX-Poo-Key: %s\r\n\r\n", SERVER_PREFIX, SERVER_HOST, POO_KEY);
  uint32_t t0 = millis();
  while (!tlsClient.available() && tlsClient.connected() && millis() - t0 < 8000) vTaskDelay(5);
  String first = tlsClient.readStringUntil('\n');
  first.trim();
  tlsClient.stop();
  Serial.printf("[server] internet self-test: %s (%lu ms)\n", first.c_str(), (unsigned long)(millis() - t0));
}
#endif
