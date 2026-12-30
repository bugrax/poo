// config.h — Poo firmware: pins, audio settings and build options.
//
// Personal settings (Wi-Fi, server, keys, UI language) live in secrets.h, which is not committed:
//   cp secrets.h.example secrets.h   and fill it in.
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h is missing: run  cp secrets.h.example secrets.h  and fill it in"
#endif

// ------------------------------------------------ UI language (screen and setup page)
#define POO_LANG_EN 1
#define POO_LANG_TR 2
#ifndef POO_LANG
#define POO_LANG POO_LANG_EN
#endif
#if POO_LANG != POO_LANG_EN && POO_LANG != POO_LANG_TR
#error "POO_LANG must be POO_LANG_EN or POO_LANG_TR"
#endif

// ------------------------------------------------ settings from secrets.h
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
#ifndef SERVER_HOST
#error "SERVER_HOST is not set in secrets.h"
#endif
#ifndef SERVER_PREFIX
#define SERVER_PREFIX ""              // path prefix on SERVER_HOST, e.g. "/poo"
#endif
#ifndef SERVER_LAN_PORT
#define SERVER_LAN_PORT 8790          // only used with SERVER_LAN_IP
#endif
#if defined(WIFI_SSID) && !defined(WIFI_PASS)
#define WIFI_PASS ""                  // built-in network without a password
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
#define SAMPLE_RATE   16000   // enough for speech recognition; this is also what the server gets
#define MIC_SHIFT     14      // 32-bit raw sample -> 16 bits. One less doubles the gain
#define REC_MAX_SEC   6       // longest recording while the screen is held
#define PLAY_VOLUME   0.30f   // 0..1. Deliberately low: easy on a computer's USB port
#define MAX_PLAY_GAIN 8.0f    // quiet recordings are boosted by at most this much
#define NET_VOLUME    0.70f   // volume for audio from the network (server replies), 0..1
