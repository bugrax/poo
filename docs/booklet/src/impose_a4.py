"""Lays the A5 booklet out on landscape A4 sheets: print double-sided (flip on the short edge),
stack the sheets, fold in the middle and staple.
Usage: python impose_a4.py <a5.pdf> <a4.pdf>"""
import sys
from pypdf import PdfReader, PdfWriter, Transformation, PageObject
r = PdfReader(sys.argv[1]); N = len(r.pages); assert N % 4 == 0, f'page count must be a multiple of 4 ({N})'
W, H = 841.89, 595.28; w = float(r.pages[0].mediabox.width); x0 = (W - 2 * w) / 2
w_ = PdfWriter()
def side(a, b):
    p = PageObject.create_blank_page(width=W, height=H)
    for i, n in enumerate((a, b)):
        p.merge_transformed_page(r.pages[n - 1], Transformation().translate(x0 + i * w, 0))
    w_.add_page(p)
for k in range(N // 4):
    side(N - 2 * k, 2 * k + 1)        # front side
    side(2 * k + 2, N - 2 * k - 1)    # back side
if r.metadata and r.metadata.title: w_.add_metadata({'/Title': r.metadata.title})
w_.write(sys.argv[2]); print(N, 'pages ->', len(w_.pages), 'A4 sides')
