#!/usr/bin/env bash
# flash.sh — build the Poo firmware and upload it to the board
#
#   ./flash.sh              # find the USB port by itself and upload
#   ./flash.sh -m           # open the serial monitor after uploading
#   ./flash.sh -c           # compile only (no board needed)
#   ./flash.sh -p /dev/cu.x # give the port by hand
#   ./flash.sh -w           # upload over Wi-Fi (OTA) to $POO_ADDR (default poo.local),
#                           # with OTA_PASS from secrets.h
#
# Needs arduino-cli with the esp32 core and "GFX Library for Arduino" installed.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Waveshare ESP32-S3-Touch-LCD-1.28: ESP32-S3R2, 16 MB flash, 2 MB quad PSRAM.
FQBN="esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,CDCOnBoot=default,USBMode=hwcdc,CPUFreq=240,FlashMode=qio"

usage() { echo "usage: $0 [-p port] [-m] [-c] [-w]" >&2; }

PORT=""; MONITOR=0; COMPILE_ONLY=0; WIFI=0
while getopts "p:mcwh" opt; do
  case "$opt" in
    p) PORT="$OPTARG" ;;
    m) MONITOR=1 ;;
    c) COMPILE_ONLY=1 ;;
    w) WIFI=1 ;;
    h) usage; exit 0 ;;
    *) usage; exit 1 ;;
  esac
done

if [[ ! -f "$DIR/secrets.h" ]]; then
  echo "secrets.h is missing. Create it first:  cp secrets.h.example secrets.h  and fill it in." >&2
  exit 1
fi

arduino-cli compile --fqbn "$FQBN" --build-path "$DIR/build" "$DIR"
[[ "$COMPILE_ONLY" == "1" ]] && exit 0

if [[ "$WIFI" == "1" ]]; then
  ESPOTA="$(ls ~/Library/Arduino15/packages/esp32/hardware/esp32/*/tools/espota.py \
                ~/.arduino15/packages/esp32/hardware/esp32/*/tools/espota.py 2>/dev/null | tail -1 || true)"
  if [[ -z "$ESPOTA" ]]; then
    echo "espota.py not found: is the esp32 core installed with arduino-cli?" >&2
    exit 1
  fi
  PASS="$(sed -n 's/^#define OTA_PASS  *"\([^"]*\)".*/\1/p' "$DIR/secrets.h")"
  if [[ -z "$PASS" ]]; then
    echo "OTA_PASS not found in secrets.h" >&2
    exit 1
  fi
  HOST="${POO_ADDR:-poo.local}"
  echo "Uploading over Wi-Fi: $HOST"
  set +e
  python3 "$ESPOTA" -i "$HOST" -p 3232 -a "$PASS" -f "$DIR/build/$(basename "$DIR").ino.bin" -r 2>&1 | tr '\r' '\n' | grep -v '^Uploading'
  rc=${PIPESTATUS[0]}
  set -e
  if [[ $rc -ne 0 ]]; then
    echo "UPLOAD FAILED (espota exit code $rc). Is Poo on and on the same network? If its address changed: POO_ADDR=<ip> ./flash.sh -w" >&2
    exit 1
  fi
  echo "Uploaded."
  exit 0
fi

if [[ -z "$PORT" ]]; then
  PORT="$(ls /dev/cu.usbmodem* /dev/cu.wchusbserial* /dev/ttyACM* /dev/ttyUSB* 2>/dev/null | head -1 || true)"
fi
if [[ -z "$PORT" ]]; then
  echo "Board not found. Check the USB cable or give the port with -p." >&2
  exit 1
fi
echo "Port: $PORT"
arduino-cli upload -p "$PORT" --fqbn "$FQBN" --input-dir "$DIR/build" "$DIR"
echo "Uploaded."
if [[ "$MONITOR" == "1" ]]; then
  echo "Serial monitor (Ctrl-C to quit)"
  arduino-cli monitor -p "$PORT" -c baudrate=115200
fi
