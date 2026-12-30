#!/bin/sh
# Rebuilds the booklet PDFs in this folder, in English and Turkish:
#   poo-booklet-<lang>.pdf          A5, for reading on screen
#   poo-booklet-<lang>-a4-fold.pdf  A4, print double-sided (flip on the short edge), fold and staple
# Needs Python 3 with Pillow and pypdf, and Google Chrome or Chromium to print the HTML to PDF.
#   PYTHON=/path/to/python CHROME=/path/to/chrome ./build.sh
set -e
cd "$(dirname "$0")"
PY=${PYTHON:-python3}
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for lang in en tr; do
  "$PY" src/build_booklet.py src/images "$TMP/poo-booklet-$lang.html" --lang "$lang"
  # alarm: headless Chrome sometimes stays open after printing
  perl -e 'alarm 120; exec @ARGV' "$CHROME" --headless=new --disable-gpu --allow-file-access-from-files \
    --user-data-dir="$TMP/chrome" --no-pdf-header-footer --print-to-pdf="$PWD/poo-booklet-$lang.pdf" \
    "file://$TMP/poo-booklet-$lang.html" 2>/dev/null
  "$PY" src/impose_a4.py "poo-booklet-$lang.pdf" "poo-booklet-$lang-a4-fold.pdf"
done
rm -rf src/__pycache__
