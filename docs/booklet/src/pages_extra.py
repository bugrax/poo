"""Extra booklet drawings: the bench-test panels (same layout as the web animation in docs/wiring/index.html)
and the multimeter pages. Every function takes L, the string table of the current language (booklet_text.py)."""
K = '#1a1a1a'
COL = dict(red='#d62828', blk='#1a1a1a', ora='#f08c00', blu='#1971c2', grn='#2b8a3e', yel='#c9a400', pur='#8e44ad',
           tea='#0c8599', pnk='#e64980', gry='#b0b0b0')
OLD = '#cfcfcf'      # wires attached in earlier steps


def tx(x, y, t, s=3.2, a='start', w=400, c=K):
    return f'<text x="{x}" y="{y}" font-size="{s}" text-anchor="{a}" font-weight="{w}" fill="{c}">{t}</text>'


def cross(x, y, w, h, sw=1.6):
    return f'<path d="M{x} {y}L{x+w} {y+h}M{x+w} {y}L{x} {y+h}" stroke="{COL["red"]}" stroke-width="{sw}" stroke-linecap="round"/>'


def tick(x, y, s=1):
    return f'<path d="M{x} {y}l{2.2*s} {2.4*s} {4.4*s} -5.4" fill="none" stroke="{COL["grn"]}" stroke-width="{1.3*s}" stroke-linecap="round" stroke-linejoin="round"/>'


# ------------------------------------------------------------------ bench test
TY = lambda n: 100 + (n - 1) * 38           # cable end
PY = lambda n: 268 + (n - 1) * 11.5         # socket pin on the board
WIRE = {1: 'blk', 2: 'red', 3: 'gry', 4: 'gry', 5: 'blk', 6: 'ora', 7: 'blu', 8: 'grn', 9: 'yel', 10: 'tea', 11: 'pur', 12: 'pnk'}
MP = dict(LR=214, GND=246, VDD=278, SCK=310, WS=342, SD=374)
AP = dict(LRC=446, BCLK=468, DIN=490, GAIN=512, SD=534, GND=556, VIN=578)
WIRES = [  # step, color, path
    (4, 'blk', f'M442,{TY(5)} H560 V{MP["GND"]} H650'),
    (4, 'blk', f'M650,{MP["LR"]} C624,{MP["LR"]} 624,{MP["GND"]} 650,{MP["GND"]}'),
    (4, 'ora', f'M442,{TY(6)} H560 V{MP["VDD"]} H650'),
    (4, 'blu', f'M442,{TY(7)} H560 V{MP["SCK"]} H650'),
    (4, 'grn', f'M442,{TY(8)} H560 V{MP["WS"]} H650'),
    (4, 'yel', f'M442,{TY(9)} H560 V{MP["SD"]} H650'),
    (5, 'blk', f'M442,{TY(1)} H975 V650 H610 V{AP["GND"]} H650'),
    (5, 'red', f'M442,{TY(2)} H958 V635 H626 V{AP["VIN"]} H650'),
    (5, 'tea', f'M442,{TY(10)} H600 V{AP["LRC"]} H650'),
    (5, 'pur', f'M442,{TY(11)} H600 V{AP["BCLK"]} H650'),
    (5, 'pnk', f'M442,{TY(12)} H600 V{AP["DIN"]} H650'),
]


def _wire(d, col, w, new=True):
    c = COL[col] if new else OLD
    return (f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{w+3.5}" stroke-linecap="round" stroke-linejoin="round"/>'
            f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>')


def _outline_union(shapes, sw=2.6):
    """Merged outline: draw every shape with a thick stroke first, then all fills on top, so inner seams disappear."""
    a = ''.join(s.replace('/>', f' fill="#fff" stroke="{K}" stroke-width="{sw*2}"/>') for s in shapes)
    return a + ''.join(s.replace('/>', ' fill="#fff"/>') for s in shapes)


def bench(L, step, box, w_mm, fs=15):
    """Bench-test panel. step: 2 cable, 3 measure, 4 mic, 5 amp board, 6 plug in and listen."""
    x0, y0, x1, y1 = box
    s = f'<svg viewBox="{x0} {y0} {x1-x0} {y1-y0}" style="width:{w_mm}mm;display:block;margin:0 auto">'
    s += '<defs><pattern id="bbh" width="10" height="10" patternUnits="userSpaceOnUse"><circle cx="5" cy="5" r="1.4" fill="#c9c9c9"/></pattern></defs>'
    for x, y, w, h in ((622, 182, 212, 226), (622, 418, 222, 196)):
        s += f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#f6f6f6" stroke="#bdbdbd" stroke-width="1.5"/><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="url(#bbh)"/>'
    # board, back side
    if step != 6:
        s += tx(150, 192, L['b_board'], fs + 1, 'middle', 700)
    s += f'<circle cx="150" cy="330" r="125" fill="#fff" stroke="{K}" stroke-width="2.6"/>'
    s += f'<rect x="120" y="300" width="60" height="60" rx="5" fill="#e6e6e6" stroke="{K}" stroke-width="1.6"/>' + tx(150, 335, 'ESP32-S3', 12, 'middle', 700)
    for x, y, w, h in ((74, 262, 26, 12), (70, 372, 18, 10), (196, 300, 12, 20)):
        s += f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="#e6e6e6" stroke="{K}" stroke-width="1.2"/>'
    for y, t in ((252, 'RESET'), (410, 'BOOT')):
        s += f'<rect x="214" y="{y-11}" width="22" height="22" rx="3" fill="#fff" stroke="{K}" stroke-width="1.6"/><circle cx="225" cy="{y}" r="6" fill="{K}"/>' + tx(206, y + 5, t, fs - 1, 'end', 700)
    s += f'<rect x="257" y="261" width="24" height="141" rx="3" fill="#fff" stroke="{K}" stroke-width="1.6"/>'
    s += ''.join(f'<rect x="262" y="{PY(n)-3}" width="13" height="6" rx="1" fill="#777"/>' for n in range(1, 13))
    s += tx(251, 273, '1', fs - 2, 'end', 800) + tx(251, 399, '12', fs - 2, 'end', 800)
    s += f'<rect x="128" y="446" width="44" height="14" rx="7" fill="#ddd" stroke="{K}" stroke-width="1.4"/>' + tx(150, 437, 'USB-C', fs - 3, 'middle', 700)
    # mic (seen from above: metal can underneath, sound hole on top)
    s += _outline_union(['<rect x="646" y="198" width="62" height="192" rx="12"/>', '<circle cx="752" cy="294" r="62"/>'])
    s += f'<circle cx="752" cy="294" r="9" fill="#fff" stroke="{K}" stroke-width="1.6"/><circle cx="752" cy="294" r="3.5" fill="{K}"/>'
    s += tx(758, 266, 'INMP441', fs, 'middle', 800) + tx(758, 328, L['b_sound_hole'], fs - 3, 'middle')
    s += ''.join(f'<rect x="650" y="{y-5}" width="10" height="10" rx="2" fill="{K}"/>' + tx(666, y + fs * .33, n.replace('LR', 'L/R'), fs, w=700) for n, y in MP.items())
    # amp board
    s += f'<rect x="646" y="430" width="180" height="170" rx="10" fill="#fff" stroke="{K}" stroke-width="2.6"/>' + tx(760, 458, L['b_amp'], fs, 'middle', 800)
    s += f'<rect x="722" y="478" width="40" height="40" rx="4" fill="{K}"/>' + tx(742, 540, 'MAX98357', fs - 4, 'middle', 700)
    s += f'<rect x="796" y="486" width="30" height="72" rx="3" fill="#fff" stroke="{K}" stroke-width="1.6"/><circle cx="811" cy="506" r="7" fill="#ddd" stroke="{K}" stroke-width="1.2"/><circle cx="811" cy="540" r="7" fill="#ddd" stroke="{K}" stroke-width="1.2"/>'
    s += tx(790, 511, '+', fs + 2, 'end', 800) + tx(790, 546, '−', fs + 2, 'end', 800)
    for n, y in AP.items():
        empty = n in ('GAIN', 'SD')
        s += f'<rect x="650" y="{y-5}" width="10" height="10" rx="2" fill="{"#aaa" if empty else K}"/>' + tx(666, y + fs * .33, n, fs - 1, w=400 if empty else 700, c='#999' if empty else K)
    # speaker and its wires (attached in step 1)
    s += f'<circle cx="900" cy="525" r="48" fill="#fff" stroke="{K}" stroke-width="2.6"/><circle cx="900" cy="525" r="30" fill="none" stroke="{K}" stroke-width="1.4"/><circle cx="900" cy="525" r="11" fill="#ddd" stroke="{K}" stroke-width="1.2"/>'
    s += tx(900, 596, L['b_speaker'], fs, 'middle', 700)
    s += _wire('M818,506 H856', 'red', 5, False) + _wire('M818,540 H856', 'blk', 5, False)
    # 12-wire cable
    if step >= 2:
        s += ''.join(_wire(f'M281,{PY(n)} C345,{PY(n)} 355,{TY(n)} 418,{TY(n)}', WIRE[n], 3, step == 2) for n in range(1, 13))
    # module wires
    for st, col, d in WIRES:
        if st <= step:
            s += _wire(d, col, 5, st == step)
    # cable ends
    if step >= 2:
        for n in range(1, 13):
            s += f'<circle cx="430" cy="{TY(n)}" r="12" fill="{COL[WIRE[n]]}" stroke="#fff" stroke-width="1.5"/>' + tx(430, TY(n) + 4.5, n, 13, 'middle', 800, '#fff')
        for n in (3, 4):
            s += f'<rect x="444" y="{TY(n)-9}" width="26" height="18" rx="3" fill="#e8dfc8" stroke="{K}" stroke-width="1.4"/><path d="M450 {TY(n)-9}l-4 18M458 {TY(n)-9}l-4 18M466 {TY(n)-9}l-4 18" stroke="#b9ab8a" stroke-width="1.2"/>'
        if step <= 3:
            s += tx(478, (TY(3) + TY(4)) / 2 + 5, L['b_tape'], fs, w=700)
    if step == 2:
        s += f'<circle cx="268.5" cy="{PY(1)}" r="11" fill="none" stroke="{COL["red"]}" stroke-width="3"/><circle cx="225" cy="252" r="17" fill="none" stroke="{COL["red"]}" stroke-width="3"/>'
        s += f'<path d="M262 {PY(1)-10} Q250 236 240 250" fill="none" stroke="{COL["red"]}" stroke-width="2"/>'
    # USB cable and laptop
    if step in (3, 6):
        s += f'<path d="M150,460 V586" stroke="#555" stroke-width="7" stroke-linecap="round"/>'
        s += f'<rect x="105" y="586" width="90" height="56" rx="6" fill="#fff" stroke="{K}" stroke-width="2"/><rect x="113" y="593" width="74" height="42" rx="3" fill="#eee" stroke="{K}" stroke-width="1.2"/><rect x="90" y="642" width="120" height="9" rx="4" fill="#fff" stroke="{K}" stroke-width="2"/>' + tx(150, 620, L['b_laptop'], fs + 1, 'middle', 800)
    # multimeter
    if step == 3:
        s += f'<path d="M332 514 L418 {TY(2)}" stroke="{COL["red"]}" stroke-width="2.4" stroke-dasharray="7 6" fill="none"/>'
        s += f'<path d="M294 514 L418 {TY(1)}" stroke="#fff" stroke-width="6"/><path d="M294 514 L418 {TY(1)}" stroke="{K}" stroke-width="3.5"/>'
        s += f'<path d="M332 514 L418 {TY(6)}" stroke="#fff" stroke-width="6"/><path d="M332 514 L418 {TY(6)}" stroke="{COL["red"]}" stroke-width="3.5"/>'
        s += f'<rect x="262" y="512" width="100" height="140" rx="12" fill="#fff" stroke="{K}" stroke-width="2.6"/><rect x="274" y="524" width="76" height="36" rx="4" fill="#eee" stroke="{K}" stroke-width="1.4"/>' + tx(312, 550, L['b_33'], 20, 'middle', 800)
        s += f'<circle cx="312" cy="604" r="24" fill="#fff" stroke="{K}" stroke-width="2"/><path d="M312 604 L296 590" stroke="{K}" stroke-width="4" stroke-linecap="round"/>'
        s += tx(470, TY(2) + 5, L['b_to5'], fs + 1, w=800, c=COL['red']) + tx(470, TY(6) + 5, L['b_to33'], fs + 1, w=800, c=COL['ora'])
    # front face and music notes
    if step == 6:
        s += f'<rect x="10" y="8" width="196" height="176" rx="14" fill="#fff" stroke="{K}" stroke-width="2"/><circle cx="108" cy="90" r="74" fill="#7a4a26"/><circle cx="108" cy="90" r="69" fill="none" stroke="{COL["grn"]}" stroke-width="7"/>'
        s += '<ellipse cx="84" cy="76" rx="14" ry="18" fill="#fff"/><ellipse cx="132" cy="76" rx="14" ry="18" fill="#fff"/><circle cx="86" cy="78" r="7" fill="#1a0f0a"/><circle cx="134" cy="78" r="7" fill="#1a0f0a"/>'
        s += '<path d="M80,106 Q108,132 136,106" stroke="#3c190c" stroke-width="7" fill="none" stroke-linecap="round"/>' + tx(108, 178, L['b_front'], fs, 'middle', 700)
        for i, (x, y) in enumerate(((862, 462), (896, 446), (930, 460))):
            s += f'<ellipse cx="{x}" cy="{y}" rx="7" ry="5" fill="{K}"/><rect x="{x+5}" y="{y-26}" width="3" height="26" fill="{K}"/>'
    return s + '</svg>'


# ------------------------------------------------------------------ multimeter
def meter(L, x, y, s=1.0, display='0.00', dial='off', beep=False):
    """Simple multimeter. dial: off | v20 | beep | ohm"""
    a = {'off': -90, 'v20': -150, 'beep': 90, 'ohm': 150}[dial]
    import math
    px, py = 13 * math.cos(math.radians(a)), 13 * math.sin(math.radians(a))
    g = f'<g transform="translate({x} {y}) scale({s})" stroke-linejoin="round">'
    g += f'<rect x="0" y="0" width="52" height="96" rx="6" fill="#fff" stroke="{K}" stroke-width="1"/>'
    g += f'<rect x="6" y="6" width="40" height="17" rx="2" fill="#eef2ea" stroke="{K}" stroke-width=".6"/>' + tx(26, 18.6, display, 8.4, 'middle', 800)
    g += f'<circle cx="26" cy="52" r="17" fill="#fff" stroke="{K}" stroke-width=".7"/><circle cx="26" cy="52" r="10" fill="#e9e9e9" stroke="{K}" stroke-width=".7"/>'
    g += f'<path d="M26 52 L{26+px:.2f} {52+py:.2f}" stroke="{K}" stroke-width="2.4" stroke-linecap="round"/>'
    g += tx(26, 33.6, 'OFF', 2.6, 'middle', 700)
    g += tx(9.2, 41.8, 'V⎓', 3.2, 'middle', 800, COL['red'] if dial == 'v20' else K) + tx(12.5, 46.4, '20', 2.4, 'middle', 700, COL['red'] if dial == 'v20' else K)
    g += tx(43.5, 42.4, 'V~', 3.2, 'middle', 700) + tx(9.6, 66.2, 'Ω', 3.4, 'middle', 700) + tx(43.5, 66.2, 'A', 3.4, 'middle', 700)
    g += f'<g fill="none" stroke="{COL["red"] if dial == "beep" else K}" stroke-width=".55"><circle cx="23.4" cy="72.6" r=".9" fill="{COL["red"] if dial == "beep" else K}"/><path d="M25 71Q26.4 72.6 25 74.2M26.6 69.8Q28.8 72.6 26.6 75.4"/></g>'
    for jx, lab_, col in ((9, '10A', '#999'), (26, 'VΩ', COL['red']), (43, 'COM', K)):
        g += f'<circle cx="{jx}" cy="86" r="3.6" fill="#fff" stroke="{col}" stroke-width="1.2"/><circle cx="{jx}" cy="86" r="1.4" fill="{K}"/>' + tx(jx, 93.2, lab_, 2.5, 'middle', 700)
    if beep:
        g += f'<g fill="none" stroke="{K}" stroke-width=".7"><path d="M53 10q3 4 0 8M56 7q5 7 0 14"/></g>' + tx(62, 16, L['beep'], 3.4, w=800)
    return g + '</g>'


def lead(pts, col, w=1.1):
    d = 'M' + ' '.join(f'{x},{y}' for x, y in pts)
    return f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{w+1}"/><path d="{d}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'


def probe(x, y, r, col):
    """Probe: (x, y) is the sharp tip, r the angle in degrees."""
    return (f'<g transform="translate({x} {y}) rotate({r})"><path d="M0 0 L3 -0.6 V0.6 Z" fill="#888"/><rect x="3" y="-1.5" width="10" height="3" rx="1.2" fill="{col}"/>'
            f'<rect x="12" y="-1.1" width="3" height="2.2" fill="#555"/></g>')


def tip(x, y, n):
    return f'<circle cx="{x}" cy="{y}" r="3.2" fill="{COL[WIRE[n]]}"/>' + tx(x, y + 1.2, n, 3.3, 'middle', 800, '#fff')


def meter_intro(L):
    s = '<svg viewBox="0 0 132 150" style="width:132mm;display:block">'
    s += meter(L, 6, 6, 1.32, '0.00', 'off')
    s += lead([(62.8, 119.5), (53, 129.5), (49, 140), (40, 146)], K, 1.4) + lead([(40.3, 119.5), (30.8, 129.5), (25, 140), (16, 144)], COL['red'], 1.4)
    s += probe(40, 146, 180, K) + probe(16, 144, 180, COL['red'])
    num = lambda x, y, n: f'<circle cx="{x}" cy="{y}" r="3.2" fill="#fff" stroke="{K}" stroke-width=".5"/>' + tx(x, y + 1.2, n, 3.5, 'middle', 800)
    line = lambda pts: '<polyline points="' + ' '.join(f'{x},{y}' for x, y in pts) + f'" fill="none" stroke="{K}" stroke-width=".35"/>'
    s += line([(58.7, 20), (76.8, 12)]) + num(80, 12, 1)
    s += line([(12, 56.5), (12, 42), (76.8, 42)]) + num(80, 42, 2)
    s += line([(62.7, 74.6), (76.8, 66)]) + num(80, 66, 3)
    s += line([(40.5, 101.8), (76.8, 88)]) + num(80, 88, 4)
    for jx, n in ((45.8, 5), (68.3, 6), (23.4, 7)):
        s += num(jx, 112, n)
    for y, n, (a, bs) in zip((12, 42, 66, 88, 106, 121, 136), range(1, 8), L['meter_rows']):
        if n >= 5:
            s += num(80, y, n)
        s += tx(86, y - .4, a, 3.6, w=800) + ''.join(tx(86, y + 3.8 + i * 3.6, t, 2.9) for i, t in enumerate(bs))
    s += cross(112, 132, 6, 5.2, 1.2)
    return s + '</svg>'


def meter_checks(L):
    s = '<svg viewBox="0 0 132 160" style="width:132mm;display:block">'
    box = lambda x, y, w, h: f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="none" stroke="{K}" stroke-width=".6"/>'
    circ = lambda x, y, t: f'<circle cx="{x}" cy="{y}" r="3.4" fill="#fff" stroke="{K}" stroke-width=".45"/>' + tx(x, y + 1.3, t, 3.8, 'middle', 800)
    # a) voltage
    s += box(0, 0, 132, 62) + circ(6, 6, 'a') + tx(12, 7.4, L['volt_title'], 3.8, w=800)
    s += meter(L, 6, 13, .5, '3.30', 'v20')
    s += lead([(27.5, 56), (34, 58), (44, 40), (54, 33)], K, 1) + probe(54, 33, 200, K)
    s += lead([(19, 56), (24, 59.5), (44, 52), (54, 50)], COL['red'], 1) + probe(54, 50, 175, COL['red'])
    s += tip(58.5, 31.5, 1) + tip(58.5, 50, 6) + tx(63.5, 32.8, 'GND', 3, w=700) + tx(63.5, 51.4, L['volt_reading'], 3, w=700)
    for i, t in enumerate(L['volt_steps']):
        s += circ(81, 15 + i * 8.6, str(i + 1)).replace('r="3.4"', 'r="2.8"').replace('font-size="3.8"', 'font-size="3.1"') + tx(86, 16.2 + i * 8.6, t, 3)
    s += tx(77, 52, L['volt_minus'][0], 2.9, w=700) + tx(77, 56, L['volt_minus'][1], 2.9)
    # b) continuity
    s += box(0, 66, 132, 50) + circ(6, 72, 'b') + tx(12, 73.4, L['cont_title'], 3.8, w=800)
    s += meter(L, 6, 78, .36, '000', 'beep', beep=True)
    s += lead([(21.5, 109), (24, 113), (30, 108), (30.4, 97.6)], K, .9) + lead([(15.4, 109), (17, 114.4), (28, 114.4), (34, 109), (30.4, 102.6)], COL['red'], .9)
    s += probe(44.6, 99.8, 192, K) + probe(44.6, 100.4, 168, COL['red'])
    s += tx(45, 108.4, L['cont_tips'][0], 2.8, 'middle', 700) + tx(45, 112, L['cont_tips'][1], 2.8, 'middle')
    s += tx(62, 82, L['cont_unplugged'], 3, w=800)
    c = L['cont_lines']
    s += tx(62, 88, c[0], 2.9) + tx(62, 92.2, c[1], 2.9)
    s += tx(62, 98.4, c[2], 2.9)
    s += tx(62, 104.6, c[3], 2.9) + tx(62, 108.8, c[4], 2.9)
    # c) careful
    s += box(0, 120, 64, 40) + box(68, 120, 64, 40)
    pins = ''.join(f'<rect x="{14+i*4}" y="132" width="2" height="9" fill="{K}"/>' for i in range(8))
    s += f'<rect x="11" y="129" width="34" height="5" rx="1" fill="#fff" stroke="{K}" stroke-width=".6"/>' + pins + probe(23.2, 138, 300, COL['red']) + cross(46, 126, 12, 12, 1.4)
    a = L['cont_socket']
    s += tx(32, 150, a[0], 3, 'middle', 800) + tx(32, 154.2, a[1], 2.8, 'middle') + tx(32, 158, a[2], 2.8, 'middle')
    s += lead([(76, 136), (100, 136)], COL['ora'], 1.6) + f'<rect x="100" y="134" width="9" height="4" fill="#bbb" stroke="{K}" stroke-width=".5"/><rect x="109" y="135.2" width="6" height="1.6" fill="#999"/>'
    s += probe(115.4, 136, 300, COL['red']) + tick(118, 128, 1.1)
    s += tx(100, 150, L['cont_end'][0], 3, 'middle', 800) + tx(100, 154.2, L['cont_end'][1], 2.8, 'middle')
    return s + '</svg>'
