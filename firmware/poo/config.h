// config.h — Poo firmware: pins, audio settings and build options.
//
// Personal settings (Wi-Fi, Gemini API key or server host, keys, UI language) live in secrets.h,
// which is not committed:
//   cp secrets.h.example secrets.h   and fill it in.
//
// Mode selection (automatic from secrets.h, or override with POO_GEMINI_LIVE):
//   - Serverless Gemini Live (POO_GEMINI_LIVE = 1): GEMINI_API_KEY set without SERVER_HOST
//   - Self-hosted server     (POO_GEMINI_LIVE = 0): SERVER_HOST set
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h is missing: run  cp secrets.h.example secrets.h  and fill it in"
#endif

// ------------------------------------------------ mode selection
#ifndef POO_GEMINI_LIVE
#if defined(GEMINI_API_KEY) && !defined(SERVER_HOST)
#define POO_GEMINI_LIVE 1
#else
#define POO_GEMINI_LIVE 0
#endif
#endif

// ------------------------------------------------ UI language (screen, setup page and persona)
#define POO_LANG_EN 1
#define POO_LANG_TR 2
#ifndef POO_LANG
#define POO_LANG POO_LANG_EN
#endif
#if POO_LANG != POO_LANG_EN && POO_LANG != POO_LANG_TR
#error "POO_LANG must be POO_LANG_EN or POO_LANG_TR"
#endif

// ------------------------------------------------ common settings from secrets.h
#ifndef POO_KEY
#error "POO_KEY is not set in secrets.h"
#endif
#ifndef OTA_PASS
#error "OTA_PASS is not set in secrets.h"
#endif
#ifndef SETUP_PASS
#error "SETUP_PASS is not set in secrets.h"
#endif
static_assert(sizeof(SETUP_PASS) >= 9 && sizeof(SETUP_PASS) <= 64,
              "SETUP_PASS must be 8 to 63 characters long (Wi-Fi WPA2 rule)");

#if defined(WIFI_SSID) && !defined(WIFI_PASS)
#define WIFI_PASS ""                  // built-in network without a password
#endif

// ------------------------------------------------ mode-specific settings
#if POO_GEMINI_LIVE
#ifndef GEMINI_API_KEY
#error "GEMINI_API_KEY is not set in secrets.h"
#endif
#ifndef GEMINI_HOST
#define GEMINI_HOST "generativelanguage.googleapis.com"
#endif
#ifndef GEMINI_PORT
#define GEMINI_PORT 443
#endif
#ifndef GEMINI_MODEL
#define GEMINI_MODEL "gemini-live-1"
#endif
#ifndef GEMINI_VOICE
#define GEMINI_VOICE "Puck"
#endif
#ifndef GEMINI_CARTOON_PITCH
#define GEMINI_CARTOON_PITCH 0.0f     // semitones (0 = off, 2.0 = light, 3.5 = cartoon, 5.0 = squeaky)
#endif
#ifndef GEMINI_MEMORY_MINUTES
#define GEMINI_MEMORY_MINUTES 10
#endif
#else // !POO_GEMINI_LIVE (self-hosted server mode)
#ifndef SERVER_HOST
#error "Set either GEMINI_API_KEY (serverless mode) or SERVER_HOST (server mode) in secrets.h"
#endif
#ifndef SERVER_PREFIX
#define SERVER_PREFIX ""              // path prefix on SERVER_HOST, e.g. "/poo"
#endif
#ifndef SERVER_LAN_PORT
#define SERVER_LAN_PORT 8790          // only used with SERVER_LAN_IP
#endif
#endif

// ------------------------------------------------ the board's own parts
// Waveshare ESP32-S3-Touch-LCD-1.28
#define PIN_LCD_DC    8
#define PIN_LCD_CS    9
#define PIN_LCD_SCLK 10
#define PIN_LCD_MOSI 11
#define PIN_LCD_RST  14
#define PIN_LCD_BL    2

#define PIN_I2C_SDA   6
#define PIN_I2C_SCL   7
#define TOUCH_I2C_ADDR 0x15

// ------------------------------------------------ 12-pin SH1.0 cable
// Pin 1 is on the RESET button side.
//   1 GND      -> amp GND
//   2 VSYS     -> amp VIN (5 V while the board is powered over USB)
//   5 GND      -> mic GND and L/R
//   6 3V3      -> mic VDD
//   7 GPIO15   -> mic SCK
//   8 GPIO16   -> mic WS
//   9 GPIO17   -> mic SD
//  10 GPIO18   -> amp LRC
//  11 GPIO21   -> amp BCLK
//  12 GPIO33   -> amp DIN
#define PIN_MIC_SCK  15
#define PIN_MIC_WS   16
#define PIN_MIC_SD   17
#define PIN_AMP_LRC  18
#define PIN_AMP_BCLK 21
#define PIN_AMP_DIN  33

// ------------------------------------------------ audio
#define MIC_SAMPLE_RATE 16000
#define SAMPLE_RATE     MIC_SAMPLE_RATE

#if POO_GEMINI_LIVE
// Separate I2S peripherals allow native Gemini Live rates with zero resampling:
//   - mic captures at 16 kHz mono 16-bit PCM (exact Gemini Live input rate)
//   - amp plays at 24 kHz mono->stereo 16-bit PCM (exact Gemini Live output rate)
#define AMP_SAMPLE_RATE 24000
#define REC_MAX_SEC     15            // cold-start/offline buffered fallback cap (live WS streaming has no limit)
#else
#define AMP_SAMPLE_RATE 16000         // enough for speech recognition; this is also what the server gets
#define REC_MAX_SEC     6             // longest recording while the screen is held
#endif

#define MIC_SHIFT     14      // 32-bit raw sample -> 16 bits. One less doubles the gain
#define PLAY_VOLUME   0.30f   // 0..1. Deliberately low: easy on a computer's USB port
#define MAX_PLAY_GAIN 8.0f    // quiet recordings are boosted by at most this much
#define NET_VOLUME    0.70f   // volume for audio from the network (replies), 0..1
