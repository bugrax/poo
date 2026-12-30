// lang.h — everything Poo shows to people: the screen and the Wi-Fi setup page.
//
// The language is chosen at compile time with POO_LANG (POO_LANG_EN or POO_LANG_TR, set it in
// secrets.h; default English). To add a language, add a POO_LANG_xx value in config.h and one
// more block below with the same names.
//
// Screen strings stay plain ASCII: the LCD's built-in font has no accented letters, so Turkish
// is written without them there (e.g. "sifre"). The setup page is UTF-8 HTML and uses proper letters.
#pragma once
#include "config.h"

#if POO_LANG == POO_LANG_TR
// ================================================================ Turkish
#ifndef SETUP_AP_NAME
#define SETUP_AP_NAME "Poo-Kurulum"        // Wi-Fi network Poo opens for setup
#endif

// ---- screen (ASCII only)
#define TXT_SCAN_QR          "telefonla QR'i okut"
#define TXT_NETWORK_LABEL    "ag: "
#define TXT_PASSWORD_LABEL   "sifre: "
#define TXT_SETUP_TRYING     "deniyorum: %.14s"
#define TXT_SETUP_FAILED     "olmadi, sifre dogru mu?"
#define TXT_WIFI_SEARCHING   "wifi araniyor"
#define TXT_WIFI_CONNECTING  "baglaniyor: %.16s"
#define TXT_WIFI_SETUP       "wifi kurulumu"
#define TXT_WIFI_LOST        "wifi koptu"
#define TXT_HOLD_TO_TALK     "basili tut, konus"
#define TXT_THINKING         "dusunuyorum"     // followed by 0-3 animated dots
#define TXT_LISTENING        "dinliyorum %.1f sn"
#define TXT_NO_MIC           "MIKROFON YOK"
#define TXT_AMP_ERROR        "AMFI HATA"
#define TXT_NO_TOUCH         "DOKUNMA YOK"

// ---- setup page (UTF-8 HTML)
#define HTML_LANG            "tr"
#define PG_ROOT_TITLE        "Poo'yu internete bağla"
#define PG_CHOOSE_NETWORK    "Ağ seç"
#define PG_NO_NETWORKS       "Hiç ağ görünmüyor. Aşağıdan yeniden tara."
#define PG_TYPE_NAME         "Listede yoksa ağ adını yaz:"
#define PG_PASSWORD          "Şifre"
#define PG_SHOW_PASSWORD     "şifreyi göster"
#define PG_CONNECT           "Bağlan"
#define PG_RESCAN            "Ağları yeniden tara"
#define PG_REMEMBERS         "Poo bağlandığı ağı hatırlar; o ağın yanına bir dahaki gelişinde kendiliğinden bağlanır."
#define PG_ERROR_TITLE       "Olmadı"
#define PG_ERROR_TEXT        "Bir ağ seçili olmalı; şifre ya boş ya da en az 8 harf olmalı."
#define PG_GO_BACK           "Geri dön"
#define PG_TRYING_TITLE      "Deniyorum…"
#define PG_TRYING_BEFORE     "Poo şimdi <b>"   // + network name +
#define PG_TRYING_AFTER      "</b> ağına bağlanmayı deniyor. Poo'ya bak:"
#define PG_TRYING_OK         "🎵 Neşeli bir melodi çalıp yüzüne dönerse tamam; bu sayfayı kapatabilirsin."
#define PG_TRYING_FAIL       "😟 Üzgün bir ses çıkarırsa şifre tutmadı: telefonu yeniden " SETUP_AP_NAME " ağına bağla ve tekrar dene."
#define PG_GEMINI_TITLE      "Gemini Live ayarları"
#define PG_VOICE_LABEL       "Ses"
#define PG_VOICE_CUSTOM      "Veya özel ses adı yaz (boş = yukarıdaki):"
#define PG_LANG_LABEL        "Dil / aksan"
#define PG_LANG_AUTO         "Otomatik (iki dilli)"
#define PG_LANG_EN           "İngilizce (en-US)"
#define PG_LANG_TR           "Türkçe (tr-TR)"
#define PG_MODEL_LABEL       "Model"
#define PG_APIKEY_LABEL      "Gemini API anahtarı"
#define PG_APIKEY_HINT       "Değiştirmemek için boş bırak."
#define PG_SAVE_GEMINI       "Kaydet ve yeniden bağlan"
#define PG_SAVED_TITLE       "Kaydedildi"
#define PG_SAVED_TEXT        "Yeni Gemini ayarları kaydedildi; Poo hemen yeniden bağlanacak."
#define PG_KEY_SAVED         "anahtar kayıtlı (cihaz hafızasında)"
#define PG_KEY_BUILTIN       "yerleşik anahtar kullanılıyor"
#define PG_KEY_MISSING       "anahtar eksik"
#define PG_CARTOON_LABEL     "Çizgi film sesi"
#define PG_CARTOON_OFF       "Kapalı (normal)"
#define PG_CARTOON_LIGHT     "Hafif (+2)"
#define PG_CARTOON_MED       "Çizgi film (+3.5)"
#define PG_CARTOON_HIGH      "Tiz / komik (+5)"

#else
// ================================================================ English
#ifndef SETUP_AP_NAME
#define SETUP_AP_NAME "Poo-Setup"          // Wi-Fi network Poo opens for setup
#endif

// ---- screen (ASCII only)
#define TXT_SCAN_QR          "scan the QR with a phone"
#define TXT_NETWORK_LABEL    "network: "
#define TXT_PASSWORD_LABEL   "password: "
#define TXT_SETUP_TRYING     "trying: %.16s"
#define TXT_SETUP_FAILED     "failed - check password"
#define TXT_WIFI_SEARCHING   "looking for wifi"
#define TXT_WIFI_CONNECTING  "connecting: %.16s"
#define TXT_WIFI_SETUP       "wifi setup"
#define TXT_WIFI_LOST        "wifi lost"
#define TXT_HOLD_TO_TALK     "hold and talk"
#define TXT_THINKING         "thinking"        // followed by 0-3 animated dots
#define TXT_LISTENING        "listening %.1f s"
#define TXT_NO_MIC           "NO MIC"
#define TXT_AMP_ERROR        "AMP ERROR"
#define TXT_NO_TOUCH         "NO TOUCH"

// ---- setup page (UTF-8 HTML)
#define HTML_LANG            "en"
#define PG_ROOT_TITLE        "Connect Poo to the internet"
#define PG_CHOOSE_NETWORK    "Choose a network"
#define PG_NO_NETWORKS       "No networks in sight. Scan again below."
#define PG_TYPE_NAME         "Not in the list? Type the network name:"
#define PG_PASSWORD          "Password"
#define PG_SHOW_PASSWORD     "show password"
#define PG_CONNECT           "Connect"
#define PG_RESCAN            "Scan for networks again"
#define PG_REMEMBERS         "Poo remembers the networks it joins and connects by itself the next time it is near one."
#define PG_ERROR_TITLE       "That didn't work"
#define PG_ERROR_TEXT        "Choose a network. The password must be empty or at least 8 characters."
#define PG_GO_BACK           "Go back"
#define PG_TRYING_TITLE      "Trying…"
#define PG_TRYING_BEFORE     "Poo is now trying to join <b>"   // + network name +
#define PG_TRYING_AFTER      "</b>. Watch Poo:"
#define PG_TRYING_OK         "🎵 If it plays a happy tune and shows its face again, it worked: you can close this page."
#define PG_TRYING_FAIL       "😟 If it makes a sad sound, the password did not work: connect your phone to " SETUP_AP_NAME " again and retry."
#define PG_GEMINI_TITLE      "Gemini Live settings"
#define PG_VOICE_LABEL       "Voice"
#define PG_VOICE_CUSTOM      "Or type a custom voice name (blank = dropdown):"
#define PG_LANG_LABEL        "Language / accent"
#define PG_LANG_AUTO         "Auto (bilingual)"
#define PG_LANG_EN           "English (en-US)"
#define PG_LANG_TR           "Turkish (tr-TR)"
#define PG_MODEL_LABEL       "Model"
#define PG_APIKEY_LABEL      "Gemini API key"
#define PG_APIKEY_HINT       "Leave blank to keep the current key."
#define PG_SAVE_GEMINI       "Save & reconnect"
#define PG_SAVED_TITLE       "Saved"
#define PG_SAVED_TEXT        "New Gemini settings saved; Poo will reconnect right away."
#define PG_KEY_SAVED         "key saved in device memory"
#define PG_KEY_BUILTIN       "using built-in key"
#define PG_KEY_MISSING       "no key set"
#define PG_CARTOON_LABEL     "Cartoon voice"
#define PG_CARTOON_OFF       "Off (natural)"
#define PG_CARTOON_LIGHT     "Light (+2 semitones)"
#define PG_CARTOON_MED       "Cartoon (+3.5 semitones)"
#define PG_CARTOON_HIGH      "Squeaky (+5 semitones)"

#endif
