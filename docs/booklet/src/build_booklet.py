"""A5 assembly booklet as one HTML file (print it to PDF with a browser, see ../README.md).
Usage: python build_booklet.py <images dir> <out.html> [--lang en|tr]
All visible text comes from booklet_text.py."""
import argparse, json, os, re, sys
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pages_extra as E
from booklet_text import TEXT
ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
ap.add_argument('images'); ap.add_argument('out'); ap.add_argument('--lang', default='en', choices=sorted(TEXT))
A = ap.parse_args(); D, OUT, LANG = A.images, A.out, A.lang
for k in TEXT:
    assert set(TEXT[k]) == set(TEXT['en']), f'{k}: keys differ from en: {set(TEXT[k]) ^ set(TEXT["en"])}'
L = TEXT[LANG]; M = json.load(open(D + '/markers.json'))
SRC = os.path.relpath(D, os.path.dirname(os.path.abspath(OUT)))   # image path as seen from the HTML file
FACE_TEST = 'poo-0-face-test'                                      # file name of the face test slice in hardware/print
K='#1a1a1a'; COL=dict(red='#d62828',blk='#1a1a1a',ora='#f08c00',blu='#1971c2',grn='#2b8a3e',yel='#c9a400',pur='#8e44ad',tea='#0c8599',pnk='#e64980')
def fig(name,w,over='',style=''):
    a=Image.open(f'{D}/{name}.png'); h=w*a.height/a.width; P={k:(x*w/100,y*h/100) for k,(x,y) in M[name].items()}
    return f'<div class="fig" style="width:{w}mm;height:{h:.1f}mm;{style}"><img src="{SRC}/{name}.png"><svg viewBox="0 0 {w} {h:.2f}">{over(P) if callable(over) else over}</svg></div>'
def arrow(a,b,col=K,w=1.1,head=3.2):
    import math; dx,dy=b[0]-a[0],b[1]-a[1]; L_=math.hypot(dx,dy); ux,uy=dx/L_,dy/L_; e=(b[0]-ux*head*.8,b[1]-uy*head*.8); px,py=-uy*head*.5,ux*head*.5; s=(b[0]-ux*head,b[1]-uy*head)
    return f'<line x1="{a[0]:.2f}" y1="{a[1]:.2f}" x2="{e[0]:.2f}" y2="{e[1]:.2f}" stroke="{col}" stroke-width="{w}"/><path d="M{b[0]:.2f} {b[1]:.2f}L{s[0]+px:.2f} {s[1]+py:.2f}L{s[0]-px:.2f} {s[1]-py:.2f}Z" fill="{col}"/>'
def lab(p,t,to=None,r=3.4,anchor=None):
    s=f'<line x1="{p[0]:.2f}" y1="{p[1]:.2f}" x2="{to[0]:.2f}" y2="{to[1]:.2f}" stroke="{K}" stroke-width=".35"/>' if to else ''
    return s+f'<circle cx="{p[0]:.2f}" cy="{p[1]:.2f}" r="{r}" fill="#fff" stroke="{K}" stroke-width=".45"/><text x="{p[0]:.2f}" y="{p[1]+r*.38:.2f}" font-size="{r*1.12}" text-anchor="middle" font-weight="700">{t}</text>'
def tx(x,y,t,s=3.2,a='start',w=400,c=K): return f'<text x="{x}" y="{y}" font-size="{s}" text-anchor="{a}" font-weight="{w}" fill="{c}">{t}</text>'
def pl(pts,c,w=1.0): return f'<polyline points="{" ".join(f"{x},{y}" for x,y in pts)}" fill="none" stroke="#fff" stroke-width="{w+1}"/><polyline points="{" ".join(f"{x},{y}" for x,y in pts)}" fill="none" stroke="{COL[c]}" stroke-width="{w}" stroke-linejoin="round"/>'
dot=lambda x,y,c: f'<circle cx="{x}" cy="{y}" r="1.5" fill="{COL[c]}"/>'
# ---------------------------------------------------------------- circuit
PINS=[('GND','blk'),('VSYS','red'),('RESET',None),('BOOT',None),('GND','blk'),('3V3','ora'),('GPIO15','blu'),('GPIO16','grn'),('GPIO17','yel'),('GPIO18','tea'),('GPIO21','pur'),('GPIO33','pnk')]
y=lambda i:34+(i-1)*9.2
def circuit():
    s='<svg viewBox="0 0 148 180" style="width:128mm;display:block;margin:-7mm auto 0">'
    # wires
    s+=pl([(44,y(2)),(140,y(2)),(140,172),(82,172),(82,161),(90,161)],'red')+pl([(68,y(2)),(68,36),(92,36)],'red')
    s+=pl([(44,y(1)),(58,y(1)),(58,22),(92,22)],'blk')+pl([(64,22),(64,10),(144,10),(144,176),(78,176),(78,154.5),(90,154.5)],'blk')
    s+=pl([(44,y(5)),(80,y(5)),(80,68),(90,68)],'blk')+pl([(80,y(5)),(80,74.5),(90,74.5)],'blk')
    s+=pl([(44,y(6)),(85,y(6)),(85,81),(90,81)],'ora')+pl([(44,y(7)),(84,y(7)),(84,87.5),(90,87.5)],'blu')+pl([(44,y(8)),(80,y(8)),(80,94),(90,94)],'grn')+pl([(44,y(9)),(76,y(9)),(76,100.5),(90,100.5)],'yel')
    s+=pl([(44,y(10)),(84,y(10)),(84,122),(90,122)],'tea')+pl([(44,y(11)),(80,y(11)),(80,128.5),(90,128.5)],'pur')+pl([(44,y(12)),(90,135)],'pnk')
    s+=dot(68,y(2),'red')+dot(64,22,'blk')+dot(80,y(5),'blk')+dot(78,22,'blk')+dot(78,36,'red')
    # capacitor
    s+=f'<path d="M78 22V27.6M78 30.4V36" stroke="{K}" stroke-width=".7"/><path d="M74.5 27.6H81.5" stroke="{K}" stroke-width="1"/><rect x="74.5" y="30" width="7" height="1.1" fill="#fff" stroke="{K}" stroke-width=".5"/>'+tx(82.6,34.4,'+',4,w=700)+tx(82.6,27,'−',4,w=700)
    s+=tx(71.8,30.4,'470 µF',3,'end',700)
    # display board socket
    s+=f'<rect x="6" y="26" width="38" height="117" rx="2.5" fill="#fff" stroke="{K}" stroke-width=".8"/>'+tx(25,20.5,L['c_board'],3.6,'middle',800)+tx(25,24.2,L['c_socket'],2.8,'middle')
    for i,(nm,cc) in enumerate(PINS,1):
        f=COL[cc] if cc else '#bbb'; s+=f'<circle cx="38" cy="{y(i)}" r="3" fill="{f}"/><text x="38" y="{y(i)+1.15}" font-size="3.2" fill="#fff" text-anchor="middle" font-weight="700">{i}</text>'+tx(32.5,y(i)+1.2,nm,3.4,'end',700 if cc else 400,K if cc else '#999')
        if not cc: s+=tx(46,y(i)+1.1,L['c_unused'],2.7,c='#999')
    s+=f'<path d="M9.5 34h2M9.5 135.2h2" stroke="{K}" stroke-width=".4"/>'+f'<text transform="translate(10.6 41) rotate(-90)" font-size="2.6" text-anchor="middle">RESET</text><text transform="translate(10.6 129) rotate(-90)" font-size="2.6" text-anchor="middle">BOOT</text>'
    def part(x,yy,w,h,t,sub,n,ty): return f'<rect x="{x}" y="{yy}" width="{w}" height="{h}" rx="2.5" fill="#fff" stroke="{K}" stroke-width=".8"/>'+tx(*ty,t,3.6,'middle',800)+tx(ty[0],ty[1]+3.8,sub,2.8,'middle')+lab((x+w-.5,yy+.5),n,r=3)
    s+=part(92,15,34,26,*L['c_usb'],'6',(111.5,28.5))+tx(94.5,23.3,'−',5,w=800)+tx(94.5,37.6,'+',5,w=800)
    s+=part(90,62,42,44,L['c_mic'],'INMP441','3',(117.5,83))
    for nm,q in zip(('L/R','GND','VDD','SCK','WS','SD'),(68,74.5,81,87.5,94,100.5)): s+=f'<circle cx="90" cy="{q}" r="1.1" fill="#fff" stroke="{K}" stroke-width=".5"/>'+tx(93,q+1.2,nm,3.3,w=700)
    s+=part(90,116,28,51,L['c_amp'],'MAX98357','4',(106,110.2))
    for nm,q in zip(('LRC','BCLK','DIN','GAIN','SD','GND','VIN'),(122,128.5,135,141.5,148,154.5,161)): s+=f'<circle cx="90" cy="{q}" r="1.1" fill="#fff" stroke="{K}" stroke-width=".5"/>'+tx(93,q+1.2,nm,3.3,w=400 if nm in('GAIN','SD') else 700,c='#999' if nm in('GAIN','SD') else K)
    s+=f'<path d="M118 132H125M118 146H125" stroke="{K}" stroke-width=".9"/><circle cx="129.5" cy="139" r="8" fill="#fff" stroke="{K}" stroke-width=".8"/><circle cx="129.5" cy="139" r="3" fill="none" stroke="{K}" stroke-width=".6"/>'+tx(129.5,153,L['c_speaker'],2.8,'middle')+lab((136,131.6),'5',r=2.6)
    return s+'</svg>'
# ---------------------------------------------------------------- pictograms
def man(x,y,s=1,child=False,smile=True):
    k=s*(.72 if child else 1); return f'<g transform="translate({x} {y}) scale({k})" fill="#fff" stroke="{K}" stroke-width="{.9/k**.3}" stroke-linecap="round" stroke-linejoin="round"><path d="M-6 0C-7 12-7 20-5.5 30H-.6L0 19 .6 30H5.5C7 20 7 12 6 0 5-4-5-4-6 0Z"/><circle cx="0" cy="-10" r="7"/><circle cx="-2.4" cy="-11" r=".5" fill="{K}"/><circle cx="2.4" cy="-11" r=".5" fill="{K}"/><path d="{"M-3 -7.8Q0 -5 3 -7.8" if smile else "M-3 -6.2Q0 -8.6 3 -6.2"}" fill="none"/></g>'
def iron(x,y,r=0): return f'<g transform="translate({x} {y}) rotate({r})" stroke="{K}" stroke-width=".8" fill="#fff" stroke-linejoin="round"><path d="M0 0L9 -1.1V1.1Z" fill="{K}"/><rect x="9" y="-1.6" width="6" height="3.2"/><rect x="15" y="-2.6" width="13" height="5.2" rx="2.4"/><path d="M28 0C33 0 33 5 38 5" fill="none"/></g>'
def cross(x,y,w,h): return f'<path d="M{x} {y}L{x+w} {y+h}M{x+w} {y}L{x} {y+h}" stroke="{K}" stroke-width="1.6"/>'
box=lambda x,y,w,h:f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="none" stroke="{K}" stroke-width=".6"/>'
def plug(x,y,s=1,r=0): return f'<g transform="translate({x} {y}) rotate({r}) scale({s})" fill="#fff" stroke="{K}" stroke-width=".8"><rect x="0" y="-2.2" width="5" height="4.4" rx="1.6"/><rect x="5" y="-3.4" width="9" height="6.8" rx="1.4"/><path d="M14 0H24" stroke-width="1.6"/></g>'
pages=[]
def msv(x,ok):
    """Mic on a breadboard, side view. ok=True: pins on the metal-can side, sound hole up. ok=False: the wrong way round."""
    g=f'<g transform="translate({x} 0)" fill="#fff" stroke="{K}" stroke-width=".7"><rect x="2" y="11" width="26" height="2.4"/><rect x="11.5" y="13.4" width="7" height="3.2" fill="#ccc"/><path d="M15 11V13.2" stroke="{COL["red"]}" stroke-width="1.6"/>'
    g+=''.join(f'<rect x="{q}" y="{13.4 if ok else 8.6}" width="3.4" height="2.4" fill="#e9c46a"/><path d="M{q+1.7} {15.8 if ok else 8.6}V{22 if ok else 2.4}" stroke-width="1"/>' for q in(4,22.6))+'</g>'
    return g+tx(x+15,27.5,L['right'] if ok else L['wrong'],3.4,'middle',800)+('' if ok else cross(x+4,3,22,19))
nb=lambda t: re.sub(r'(\d) (?=(V|mm|cm|g|µF)\b)',r'\1&nbsp;',t)    # keep numbers and units on one line in notes
def page(h,cls=''): pages.append(f'<section class="{cls}">{h}<div class="no">{len(pages)+1}</div></section>')
def step(n,title,body,note,parts=''):
    tag=L['tag_bench'] if isinstance(n,int) and n<=6 else (L['tag_body'] if isinstance(n,int) else '')
    return f'<div class="sh"><div class="n">{n}</div><div class="t">{"<div class=tag>"+tag+"</div>" if tag else ""}{title}</div>{"<div class=pb>"+parts+"</div>" if parts else ""}</div>{body}<div class="note">{nb(note)}</div>'
def ic(name,w,q): return f'<span class="ic"><img src="{SRC}/{name}.png" style="width:{w}mm"><b>{q}</b></span>'
# 1 cover
pages.append(f'<section class="cover"><div class="big">POO</div><div class="sub">{L["cover_sub"]}</div>{fig("cover",122,style="margin:6mm auto 0")}<div class="foot">{L["cover_foot"]}</div></section>')
# 2 read this first
s='<svg viewBox="0 0 132 168" style="width:132mm">'
s+=box(0,0,64,52)+man(17,18,.72)+iron(26,20,-12)+man(54,23,.72,True)+tx(32,49.5,L['read_adults'],3,'middle',600)
s+=box(68,0,64,52)+man(91,20,.95,True,False)+iron(98,19,-10)+cross(82,4,36,36)+tx(100,49.5,L['read_kids'],3,'middle',600)
s+=box(0,56,64,52)+f'<circle cx="32" cy="76" r="12" fill="#fff" stroke="{K}" stroke-width=".9"/><circle cx="32" cy="76" r="9.5" fill="none" stroke="{K}" stroke-width=".5"/>'+plug(45,76,.8)+f'<g transform="translate(19 76) scale(-.8 .8)">{plug(0,0)}</g>'+cross(8,59,48,36)+tx(32,101,L['read_usb'][0],3,'middle',600)+tx(32,105,L['read_usb'][1],3,'middle',600)
s+=box(68,56,64,52)+''.join(f'<rect x="{82+i*3}" y="70" width="1.6" height="12" fill="{"#d62828" if i==10 else K if i in(11,7) else "#bbb"}"/>' for i in range(12))+f'<rect x="80" y="64" width="38" height="8" fill="#fff" stroke="{K}" stroke-width=".8"/>'+tx(82.8,88,'12',4,'middle',800)+tx(115.8,88,'1',4,'middle',800)+tx(83,62.5,'BOOT',2.8,'middle')+tx(115,62.5,'RESET',2.8,'middle')+tx(100,97,L['read_pin1'][0],3,'middle',600)+tx(100,101.5,L['read_pin1'][1],3,'middle',600)
s+=box(0,112,132,54)+tx(5,119.5,L['need'],4,w=800)+iron(6,131,0)+tx(24,143,L['need_iron'],3,'middle')
s+=f'<g transform="translate(52 131)" fill="#fff" stroke="{K}" stroke-width=".8"><rect x="12" y="-3" width="15" height="6" rx="2.6"/><path d="M0 -.8H12V.8H0L-1.5 0Z"/></g>'+tx(65,143,L['need_driver'],3,'middle')
s+=f'<g transform="translate(92 128)" fill="#fff" stroke="{K}" stroke-width=".8" stroke-linejoin="round"><path d="M0 0L4 -1.6H20L24 3 21 15H14L13 5H4Z"/><path d="M10 5C9 9 12 9 13 8" fill="none"/><path d="M20 -1L27 -3" stroke-width="2"/></g>'+tx(105,149,L['need_glue'],3,'middle')
s+=f'<g transform="translate(8 149)" fill="#fff" stroke="{K}" stroke-width=".8"><rect width="11" height="14" rx="1.6"/><rect x="2" y="2" width="7" height="3.4"/><circle cx="5.5" cy="9.6" r="2.2"/></g>'+tx(22,155,L['need_meter'][0],3)+tx(22,159,L['need_meter'][1],2.7)+tx(64,157,L['need_tape'],3)+tx(64,161,L['need_ruler'],3)+'</svg>'
page(f'<h1>{L["read_title"]}</h1>'+s)
# 3 parts to print
page(f'<h1>{L["print_title"]}</h1><div class="grid2">'+''.join(f'<div class="cell {c}"><div class="lt">{l}</div><img src="{SRC}/{i}.png" style="height:{h}mm"><div class="q">1x</div><div class="c">{t}</div></div>' for (l,i,h,c),t in zip((('A','part_body',62,'wide'),('B','part_ring',38,''),('C','part_lid',36,'')),L['print_parts']))+f'</div><div class="note">{nb(L["print_note"].format(face_test=FACE_TEST))}</div>')
# 4 electronics
cells=[('1','part_display',27,'1x'),('2',None,0,'1x'),('3','part_mic',25,'1x'),('4','part_amp',25,'1x'),('5','part_speaker',25,'1x'),('6','part_usb',20,'1x'),('7',None,1,'1x'),('8','part_screw',25,'6x'),('9',None,2,L['qty_set'])]
def small(k): return ['<svg viewBox="0 0 40 26" style="height:24mm"><rect x="3" y="6" width="5" height="14" fill="#fff" stroke="#1a1a1a" stroke-width=".7"/>'+''.join(f'<path d="M8 {7+i*1.1}C20 {7+i*1.1} 22 {4+i*1.7} 36 {4+i*1.7}" stroke="#1a1a1a" stroke-width=".45" fill="none"/>' for i in range(12))+'</svg>',
 f'<svg viewBox="0 0 30 26" style="height:24mm"><rect x="9" y="2" width="11" height="15" rx="1.6" fill="#fff" stroke="{K}" stroke-width=".7"/><rect x="16.4" y="2.4" width="3.2" height="14.2" fill="#999"/><path d="M12 17V25M17 17V22" stroke="{K}" stroke-width=".7"/><text x="21.5" y="10.5" font-size="3.2" font-weight="700">−</text><text x="5" y="23" font-size="3.4" font-weight="700">+</text></svg>',
 f'<svg viewBox="0 0 40 26" style="height:24mm">'+''.join(f'<path d="M6 {6+i*4}H34" stroke="{c}" stroke-width="1.1"/><rect x="2" y="{4.8+i*4}" width="6" height="2.4" fill="{K}"/><rect x="32" y="{4.8+i*4}" width="6" height="2.4" fill="{K}"/>' for i,c in enumerate((COL['red'],COL['blk'],COL['blu'],COL['grn'])))+'</svg>'][k]
page(f'<h1>{L["elec_title"]}</h1><div class="grid3">'+''.join(f'<div class="cell"><div class="lt">{l}</div>'+(f'<img src="{SRC}/{i}.png" style="height:{h}mm">' if i else small(h))+f'<div class="q">{q}</div><div class="c">{t}</div></div>' for (l,i,h,q),t in zip(cells,L['elec_parts']))+f'</div><div class="note">{nb(L["elec_note"])}</div>')
# 5 exploded view
def ov(P):
    e=lambda k,dx,dy,t:lab((P[k][0]+dx,P[k][1]+dy),t,P[k]); s=''
    for a,b in(('a1','a1b'),('a2','a2b'),('l1','l2'),('l3','l4'),('u1','u2')): s+=f'<line x1="{P[a][0]}" y1="{P[a][1]}" x2="{P[b][0]}" y2="{P[b][1]}" stroke="{K}" stroke-width=".4" stroke-dasharray="1.6 1.2"/>'
    return s+e('body',-14,2,'A')+e('ring',5,-19,'B')+e('lid',-14,4,'C')+e('display',-5,-21,'1')+e('mic',-12,-3,'3')+e('amp',-12,-3,'4')+lab((P['speaker'][0]+30,P['speaker'][1]-3),'5',(P['speaker'][0]+17,P['speaker'][1]-1))+e('usb',3,-13,'6')+lab((P['screw'][0]-14,P['screw'][1]-3),'8',(P['screw'][0]-2.2,P['screw'][1]-6))+e('usb_screw',2,-13,'8')
page(f'<h1>{L["exploded_title"]}</h1>'+fig('exploded',126,ov,'margin:2mm auto'))
# 6 circuit
page(f'<h1>{L["circuit_title"]}</h1>'+circuit()+f'<div class="note sm">{nb(L["circuit_note"])}</div>')
# 7 the 12 wires
def ov(P):
    s=f'<rect x="{P["p1"][0]-2.6}" y="{P["p1"][1]-4.5}" width="{P["p12"][0]-P["p1"][0]+5.2}" height="10" fill="none" stroke="{COL["red"]}" stroke-width=".7" rx="1"/>' if P["p12"][0]>P["p1"][0] else f'<rect x="{P["p12"][0]-2.6}" y="{P["p12"][1]-4.5}" width="{P["p1"][0]-P["p12"][0]+5.2}" height="10" fill="none" stroke="{COL["red"]}" stroke-width=".7" rx="1"/>'
    for k,t in(('p1','1'),('p12','12')): s+=f'<line x1="{P[k][0]}" y1="{P[k][1]-5}" x2="{P[k][0]}" y2="{P[k][1]-11}" stroke="{COL["red"]}" stroke-width=".6"/>'+tx(P[k][0],P[k][1]-12,t,4.6,'middle',800,COL['red'])
    for k,t,dx in(('reset','RESET',14),('boot','BOOT',-14)): s+=f'<line x1="{P[k][0]}" y1="{P[k][1]}" x2="{P[k][0]+dx}" y2="{P[k][1]-8}" stroke="{K}" stroke-width=".4"/>'+tx(P[k][0]+dx,P[k][1]-9,t,3.6,'middle',800)
    return s+f'<line x1="{P["battery"][0]+2}" y1="{P["battery"][1]}" x2="{P["battery"][0]+14}" y2="{P["battery"][1]+5}" stroke="{K}" stroke-width=".4"/>'+tx(P['battery'][0]+15,P['battery'][1]+6,L['cable_battery'][0],3)+tx(P['battery'][0]+15,P['battery'][1]+9.8,L['cable_battery'][1],3)
rows=[(n,p[0],d) for n,p,d in zip(range(1,13),PINS,L['cable_rows'])]
page(f'<h1>{L["cable_title"]}</h1>'+fig('display_back',74,ov,'margin:7mm auto 0')+'<table>'+''.join(f'<tr class="{"off" if not PINS[a-1][1] else ""}"><td><i style="background:{COL.get(PINS[a-1][1],"#bbb")}">{a}</i></td><td><b>{b}</b></td><td>{c}</td></tr>' for a,b,c in rows)+f'</table><div class="note sm">{nb(L["cable_note"])}</div>')
# 8-9 multimeter
MM=len(pages)+1
page(f'<h1>{L["meter_title"]}</h1>'+E.meter_intro(L)+f'<div class="note sm">{nb(L["meter_note"])}</div>')
page(f'<h1>{L["checks_title"]}</h1>'+E.meter_checks(L))
# 10-15 bench test
s='<svg viewBox="0 0 132 100" style="width:132mm">'+box(0,0,64,100)+box(68,0,64,100)+lab((6,6),'3')+tx(32,7.4,L['mic'],4,'middle',800)
s+=f'<g transform="translate(1 16) scale(.94)">{msv(0,True)}{msv(35,False)}<path d="M15 1V8" stroke="{COL["red"]}" stroke-width=".8"/><path d="M15 10.4L13.4 7.4H16.6Z" fill="{COL["red"]}"/>{tx(17,4.4,L["sound"],2.8,c=COL["red"],w=700)}</g>'
s+=tx(32,54,L['s1_mic_pins'][0],3.3,'middle',800)+tx(32,58.4,L['s1_mic_pins'][1],3.3,'middle',800)+tx(32,65,L['s1_mic_hole'][0],3,'middle')+tx(32,69,L['s1_mic_hole'][1],3,'middle')
s+=f'<g stroke="{K}" stroke-width=".8"><circle cx="32" cy="84" r="9" fill="#fff"/><circle cx="32" cy="84" r="1.4" fill="{K}"/></g>'+tx(44,85,L['sound_hole'],2.8)
s+=lab((74,6),'4')+tx(100,7.4,L['amp'],4,'middle',800)
s+=f'<g stroke="{K}" stroke-width=".8"><rect x="78" y="16" width="34" height="28" rx="1.6" fill="#fff"/><rect x="91" y="25" width="8" height="8" fill="{K}"/><rect x="105" y="21" width="7" height="18" fill="#fff"/><circle cx="108.5" cy="25.5" r="1.8" fill="#ddd"/><circle cx="108.5" cy="34.5" r="1.8" fill="#ddd"/></g>'
s+=''.join(f'<rect x="79.6" y="{17.6+i*3.6}" width="2.4" height="2.4" fill="{K}"/><circle cx="80.8" cy="{18.8+i*3.6}" r="1.6" fill="none" stroke="#999" stroke-width=".5"/>' for i in range(7))
s+=tx(103.2,26.6,'+',3.6,'end',800)+tx(103.2,35.8,'−',3.6,'end',800)+tx(86,50,L['s1_amp_pins'],2.9,'middle')
s+=pl([(112,25.5),(118,25.5),(118,62),(108.5,66)],'red',1.1)+pl([(112,34.5),(115,34.5),(115,60),(106,64)],'blk',1.1)
s+=f'<circle cx="100" cy="70" r="10" fill="#fff" stroke="{K}" stroke-width=".8"/><circle cx="100" cy="70" r="4" fill="none" stroke="{K}" stroke-width=".6"/>'+lab((88,62),'5',r=3)
s+=tx(100,87,L['s1_amp_wires'][0],3,'middle',700)+tx(100,91,L['s1_amp_wires'][1],3,'middle')+tx(100,96.5,L['s1_amp_gnd'],3,'middle',800,COL['red'])+'</svg>'
page(step(1,L['s1_title'],s,L['s1_note'],ic('part_mic',11,'1x')+ic('part_amp',11,'1x')+ic('part_speaker',11,'1x')))
page(step(2,L['s2_title'],E.bench(L,2,(10,80,620,545),124),L['s2_note']))
page(step(3,L['s3_title'],E.bench(L,3,(10,80,620,660),116),L['s3_note'].format(a=MM,b=MM+1)))
page(step(4,L['s4_title'],E.bench(L,4,(380,186,845,414),128,fs=14),L['s4_note']))
page(step(5,L['s5_title'],E.bench(L,5,(380,60,1000,672),116),L['s5_note']))
page(step(6,L['s6_title'],E.bench(L,6,(0,0,1000,680),128,fs=18),L['s6_note']))

# 16 solder the power
s='<svg viewBox="0 0 132 104" style="width:132mm">'
s+=f'<g fill="#fff" stroke="{K}" stroke-width=".8"><rect x="4" y="34" width="13" height="36" rx="3"/><circle cx="10.5" cy="39" r="2"/><circle cx="10.5" cy="65" r="2"/><rect x="17" y="43" width="6" height="18"/></g>'+lab((10,27),'6')+tx(19,48.6,'−',4.4,w=800)+tx(19,60,'+',4.4,w=800)
s+=pl([(24,47),(38,47),(38,24),(70,24)],'blk',1.3)+pl([(24,58),(38,58),(38,80),(70,80)],'red',1.3)
s+=pl([(70,24),(96,12)],'blk',1.3)+pl([(70,24),(96,36)],'blk',1.3)+pl([(70,80),(96,68)],'red',1.3)+pl([(70,80),(96,92)],'red',1.3)
s+=f'<path d="M70 24V44M70 60V80" stroke="{K}" stroke-width=".9"/><rect x="61" y="44" width="18" height="16" rx="2" fill="#fff" stroke="{K}" stroke-width=".9"/><rect x="61.6" y="44.6" width="16.8" height="4" fill="#999"/>'+tx(58,48.6,'−',4.4,'end',800)+tx(58,59,'+',4.4,'end',800)+lab((85,52),'7')
s+='<circle cx="70" cy="24" r="3.4" fill="#1a1a1a"/><circle cx="70" cy="80" r="3.4" fill="#d62828"/>'+tx(70,17.5,L['s7_gnd_node'],3.4,'middle',800)+tx(70,90,L['s7_5v_node'],3.4,'middle',800)
for yy,(a,b) in zip((12,36,68,92),L['s7_rows']): s+=tx(98,yy,a,3.5,w=800)+tx(98,yy+4,b,3)
page(step(7,L['s7_title'],s+'</svg>',L['s7_note'],ic('part_usb',13,'1x')))
# 17 mic + amp board
s='<svg viewBox="0 0 132 92" style="width:132mm">'+box(0,0,64,90)+box(68,0,64,90)+lab((8,8),'3')+tx(32,9,L['mic'],4,'middle',800)+f'<circle cx="40" cy="50" r="17" fill="#fff" stroke="{K}" stroke-width=".9"/><rect x="37" y="46" width="7" height="8" fill="#ddd" stroke="{K}" stroke-width=".5"/>'
mp=[('L/R',33,'blk','5'),('GND',40,'blk','5'),('VDD',47,'ora','6'),('SCK',54,'blu','7'),('WS',61,'grn','8'),('SD',68,'yel','9')]
import math
for nm,yy,cc,nn in mp: xx=40-math.sqrt(max(0,17**2-(yy-50)**2))+1 if abs(yy-50)<17 else 40; s+=pl([(13,yy),(min(xx,36),yy)],cc,1.2)+f'<circle cx="9" cy="{yy}" r="3" fill="{COL[cc]}"/><text x="9" y="{yy+1.2}" font-size="3.4" fill="#fff" text-anchor="middle" font-weight="700">{nn}</text>'+tx(15,yy-1.2,nm,2.9,w=700)
s+=f'<path d="M23.6 33V40" stroke="{K}" stroke-width="1.4"/><circle cx="23.6" cy="33" r="1.3"/><circle cx="23.6" cy="40" r="1.3"/>'+tx(32,80,L['s8_lr'][0],3,'middle',600)+tx(32,84.5,L['s8_lr'][1],3,'middle',600)
s+=lab((76,8),'4')+tx(100,9,L['amp'],4,'middle',800)+f'<rect x="92" y="24" width="22" height="50" rx="2" fill="#fff" stroke="{K}" stroke-width=".9"/>'
for nm,yy,cc,nn in(('LRC',28,'tea','10'),('BCLK',35,'pur','11'),('DIN',42,'pnk','12'),('GAIN',49,None,''),('SD',56,None,''),('GND',63,'blk','GND'),('VIN',70,'red','5V')):
    s+=tx(94,yy+1.1,nm,3,w=700 if cc else 400,c=K if cc else '#999')
    if cc: s+=pl([(80,yy),(92,yy)],cc,1.2)+f'<circle cx="77" cy="{yy}" r="3.3" fill="{COL[cc]}"/><text x="77" y="{yy+1.05}" font-size="{2.5 if len(nn)>2 else 3.2}" fill="#fff" text-anchor="middle" font-weight="700">{nn}</text>'
s+=f'<path d="M114 42H121M114 54H121" stroke="{K}" stroke-width="1"/><circle cx="124" cy="48" r="6.6" fill="#fff" stroke="{K}" stroke-width=".8"/><circle cx="124" cy="48" r="2.4" fill="none" stroke="{K}" stroke-width=".5"/>'+lab((126,36),'5',r=3)+tx(100,82,L['s8_empty'],3,'middle',600)+tx(100,86.5,L['s8_nodes'],3,'middle',600)
page(step(8,L['s8_title'],s+'</svg>',L['s8_note']))
# 18 test with the back USB
s=f'<svg viewBox="0 0 132 92" style="width:132mm">'+box(0,0,64,90)+box(68,0,64,90)+lab((8,8),'a')+lab((76,8),'b')
s+=f'<g fill="#fff" stroke="{K}" stroke-width=".8"><rect x="19" y="16" width="26" height="36" rx="3"/><rect x="23" y="20" width="18" height="9"/><circle cx="32" cy="40" r="6"/></g>'+tx(32,27,'+5.0 V',4.4,'middle',800)+pl([(27,52),(27,62),(18,70)],'red',1.2)+pl([(37,52),(37,62),(46,70)],'blk',1.2)+tx(16,76,'VIN',3.2,'middle',800,COL['red'])+tx(48,76,'GND',3.2,'middle',800)+tx(32,86,L['s9_unplugged'],3.2,'middle',700)
s+='</svg>'
page(step(9,L['s9_title'],'<div style="position:relative">'+s+f'<div style="position:absolute;left:76mm;top:15mm">{fig("part_display",48)}</div><div style="position:absolute;left:68mm;width:64mm;top:74mm;text-align:center;font-size:3.2mm;font-weight:700">{L["s9_then"]}</div></div>',L['s9_note']))
# 19 mic
page(step(10,L['s10_title'],fig('step_mic',128,lambda P:arrow((P['m0'][0]+7,P['m0'][1]+2),(P['m2'][0]-1,P['m2'][1]))+arrow((P['m2'][0]+1.5,P['m2'][1]-1),(P['m3'][0],P['m3'][1]+1))+lab((P['mic'][0]+2,P['mic'][1]-13),'3',(P['mic'][0],P['mic'][1]-2))+tx(P['hole'][0]-30,P['hole'][1]-10,L['sound_hole'],3.4,'middle',700)+f'<line x1="{P["hole"][0]-21}" y1="{P["hole"][1]-9.6}" x2="{P["hole"][0]-1}" y2="{P["hole"][1]+1}" stroke="{K}" stroke-width=".4"/>'),L['s10_note'],ic('part_mic',11,'1x')))
# 20 face
page(step(11,L['s11_title'],fig('step_face',128,lambda P:arrow(P['s'],P['b'])+arrow(P['r'],P['r2'])+lab((P['display'][0]-1,P['display'][1]-14),'1',P['display'])+lab((P['ring'][0]+2,P['ring'][1]-11),'B',P['ring'])),L['s11_note'],ic('part_ring',11,'1x')))
# 21 usb
page(step(12,L['s12_title'],fig('step_usb',128,lambda P:arrow((P['u'][0]-1,P['u'][1]-1),P['hole'])+lab((P['u'][0]+3,P['u'][1]-15),'6',(P['u'][0]+1,P['u'][1]-4))+lab((P['s1'][0]+2,P['s1'][1]-14),'8',(P['s1'][0]+.5,P['s1'][1]+1.5))),L['s12_note'],ic('part_usb',13,'1x')+ic('part_screw',5,'2x')))
# 22 lid, top side
page(step(13,L['s13_title'],fig('step_lid',112,lambda P:arrow(P['sp1'],P['sp2'],w=1.4)+arrow((P['am1'][0],P['am1'][1]+6),P['am2'],w=1.4)+lab((P['speaker'][0]+46,P['speaker'][1]+3),'5',(P['speaker'][0]+36,P['speaker'][1]+7))+lab((P['amp'][0]-16,P['amp'][1]-2),'4',(P['amp'][0]-5,P['amp'][1]+4)),'margin:0 auto'),L['s13_note'],ic('part_speaker',11,'1x')+ic('part_amp',11,'1x')))
# 23 close
page(step(14,L['s14_title'],fig('step_close',104,lambda P:arrow((P['l1'][0]+38,P['l1'][1]+2),(P['l2'][0]+38,P['l2'][1]+10),w=1.4)+lab((P['screw'][0]-9,P['screw'][1]-9),'8',(P['screw'][0]+.3,P['screw'][1]+3))+lab((8,24),'C',(18,31)),'margin:0 auto'),L['s14_note'],ic('part_screw',5,'4x')))
# 24 done
page(step('✓',L['done_title'],fig('section',100,lambda P:lab((6,P['display'][1]-4),'1',P['display'])+lab((P['mic'][0]-13,P['mic'][1]-16),'3',P['mic'])+lab((P['speaker'][0],P['speaker'][1]-24),'5',P['speaker'])+lab((P['amp'][0]+3,P['amp'][1]-22),'4',P['amp'])+lab((P['usb'][0]-1,P['usb'][1]-15),'6',(P['usb'][0]-2,P['usb'][1]-1)),'margin:0 auto')+f'<div class="say">{L["done_say"]}</div>',L['done_note']+'<table class="ms">'+''.join(f'<tr><td>{a}</td><td>{b}</td><td>____ mm</td></tr>' for a,b in L['done_rows'])+'</table>'))
css='''@page{size:148mm 210mm;margin:0}*{box-sizing:border-box}body{margin:0;font-family:"Noto Sans","Verdana",sans-serif;color:#1a1a1a}svg text{font-family:"Noto Sans","Verdana",sans-serif}
section{width:148mm;height:210mm;padding:9mm 8mm 8mm;position:relative;overflow:hidden;break-after:page}h1{font-size:6.4mm;margin:0 0 5mm;font-weight:800}
.no{position:absolute;bottom:5mm;left:0;right:0;text-align:center;font-size:3.2mm}.cover{text-align:left}.big{font-weight:900;font-size:40mm;line-height:.95;letter-spacing:-2mm;font-family:"Futura","Verdana";}.sub{font-size:5.4mm;margin-top:1mm}.foot{position:absolute;bottom:9mm;left:8mm;font-size:3.6mm}
.fig{position:relative}.fig img{width:100%;display:block}.fig svg{position:absolute;inset:0;width:100%;height:100%;overflow:visible}
.sh{display:flex;align-items:flex-start;gap:4mm;margin-bottom:3mm;min-height:22mm}.n{font-size:22mm;line-height:.85;font-weight:900}.tag{font-size:3.1mm;font-weight:600;color:#777;margin-bottom:.8mm}.t{font-size:5.4mm;font-weight:800;padding-top:2mm;flex:1}.pb{border:.5mm solid #1a1a1a;border-radius:2mm;padding:1.5mm 2.5mm;display:flex;gap:3mm;align-items:center}.ic{display:flex;align-items:center;gap:1mm;font-size:4.4mm}
.note{position:absolute;left:8mm;right:8mm;bottom:12mm;font-size:3.5mm;line-height:1.45;border-top:.4mm solid #1a1a1a;padding-top:2.5mm}.sm{font-size:3.05mm}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:4mm}.wide{grid-column:1/3}.grid3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:3.5mm}.cell{border:.5mm solid #1a1a1a;border-radius:2mm;padding:3mm;position:relative;text-align:center;min-height:46mm;display:flex;flex-direction:column;align-items:center;justify-content:center}.lt{position:absolute;top:1.5mm;left:2.5mm;font-weight:900;font-size:6mm}.q{font-weight:900;font-size:5mm;margin-top:1mm}.c{font-size:3.1mm}
table{border-collapse:collapse;width:100%;font-size:3.35mm;margin-top:3mm}td{border-bottom:.2mm solid #bbb;padding:.75mm 1.5mm}td i{display:inline-block;width:5.4mm;height:5.4mm;border-radius:50%;color:#fff;font-style:normal;font-weight:800;text-align:center;line-height:5.4mm;font-size:3mm}.off{color:#999}.ms{font-size:3.05mm;margin-top:1.5mm}.mic{display:flex;gap:3mm;align-items:center;margin-bottom:2mm}.say{position:absolute;right:10mm;top:30mm;border:.6mm solid #1a1a1a;border-radius:6mm 6mm 6mm 0;padding:2mm 5mm;font-size:6mm;font-weight:800;background:#fff}'''
open(OUT,'w').write(f'<!doctype html><html lang="{LANG}"><meta charset="utf-8"><title>{L["title"]}</title><style>{css}</style>{"".join(pages)}</html>'); print(len(pages),'pages',LANG)
