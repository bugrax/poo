# Assembly booklet

A picture-first, flat-pack style assembly booklet for Poo, in English and Turkish (24 A5 pages).

| File | What |
| --- | --- |
| `poo-booklet-en.pdf` | English, A5, for reading on screen |
| `poo-booklet-en-a4-fold.pdf` | English, for printing: A4 landscape, print double-sided (flip on the short edge), stack the sheets, fold in the middle and staple |
| `poo-booklet-tr.pdf` | Turkish, A5 |
| `poo-booklet-tr-a4-fold.pdf` | Turkish, A4 for folding |

The animated version of the bench wiring steps is in [`../wiring/index.html`](../wiring/index.html) (`?lang=tr` for Turkish).

## Rebuild

Needs Python 3 with Pillow and pypdf (`pip install pillow pypdf`) and Google Chrome or Chromium.

```sh
./build.sh                                   # all four PDFs
PYTHON=.venv/bin/python CHROME=chromium ./build.sh
```

One language by hand:

```sh
python src/build_booklet.py src/images /tmp/poo-booklet-en.html --lang en
chrome --headless=new --allow-file-access-from-files --no-pdf-header-footer \
       --print-to-pdf=poo-booklet-en.pdf file:///tmp/poo-booklet-en.html
python src/impose_a4.py poo-booklet-en.pdf poo-booklet-en-a4-fold.pdf
```

## Sources

| File | What |
| --- | --- |
| `src/booklet_text.py` | every visible string, one table per language. To add a language, copy the `en` table, translate it and build with `--lang <code>`. Text has to fit fixed boxes, so check every page after editing. |
| `src/build_booklet.py` | page layout; writes the booklet as one HTML file |
| `src/pages_extra.py` | bench-test and multimeter drawings |
| `src/impose_a4.py` | puts the A5 pages on A4 sheets in fold-and-staple order |
| `src/images/` | rendered line drawings and `markers.json` (callout positions) |
| `src/line_art.py` | renders `src/images/` from STL files of the case; only needed when the case changes. It needs a 3D Python setup and the case parts exported in assembly position from `hardware/cad/poo.sc`; see its docstring. |
