"""Flat-pack style line drawings for the booklet: renders the PNGs in images/ and writes images/markers.json
(callout points of each drawing, in % of the image width and height).

Usage: python line_art.py <stl dir> <images dir>

<stl dir> must contain (mm, Z up, the face looks towards -Y):
  body.stl, ring.stl, lid.stl  the three case parts exported *in place* (assembly position) from
                               hardware/cad/poo.sc. The files in hardware/print/ are laid out for printing
                               (the ring and lid lie flat there), so export these from the CAD model.
  display-board.stl            3D model of the round display board, centred on its screen, screen facing +Z;
                               it is moved into the face opening here.
The speaker, amp board, mic, USB socket and screws are simple stand-in shapes built below.
Needs numpy, scipy, scikit-image, shapely, trimesh (with manifold3d for booleans), pyvista and Pillow.
The booklet itself does not need any of this: build_booklet.py only reads the finished images.
"""
import numpy as np, pyvista as pv, trimesh, sys, os, json
from PIL import Image
from scipy.ndimage import maximum_filter, gaussian_filter, binary_closing
from skimage.morphology import remove_small_objects
from trimesh.creation import cylinder, box
SRC,OUT=sys.argv[1:3]; os.makedirs(OUT,exist_ok=True)
# ---------------------------------------------------------------- case geometry (same numbers as the CAD model)
tilt=np.radians(12); n=np.array([0,-np.cos(tilt),np.sin(tilt)]); u=np.array([1.,0,0]); v=np.array([0,np.sin(tilt),np.cos(tilt)]); c=np.array([0,-58.,44.])
F=np.eye(4); F[:3,0]=u; F[:3,1]=v; F[:3,2]=n; F[:3,3]=c      # face frame -> world (x=u, y=v, z=n); the face looks 12° up
BOSS_R=42.5; SPK=(0.,-6.); SPK_R=20.; AMP=(0.,30.)            # lid screw bosses, speaker, amp board (mm)
USB_Z=25.; USB_EAR=9.; MIC_D=14.                              # back USB socket height and screw offset, mic diameter
def cyl(r,z0,z1,x=0,y=0,M=None,s=96):
    m=cylinder(radius=r,height=z1-z0,sections=s); m.apply_translation([x,y,(z0+z1)/2])
    if M is not None: m.apply_transform(M)
    return m
def bx(x0,x1,y0,y1,z0,z1,M=None):
    m=box(extents=[x1-x0,y1-y0,z1-z0]); m.apply_translation([(x0+x1)/2,(y0+y1)/2,(z0+z1)/2])
    if M is not None: m.apply_transform(M)
    return m
U=lambda *a: trimesh.boolean.union(a,engine='manifold'); D=lambda a,*b: trimesh.boolean.difference([a,*b],engine='manifold'); I=lambda *a: trimesh.boolean.intersection(a,engine='manifold')
MIC_W,MIC_B=-14.,-6.          # CAD model: the mic sits 14 mm behind the face and 6 mm lower than in v1 (ceiling b=24)
def parts():
    """Body, ring and lid from the CAD export, in assembly position; the hardware as simple shapes."""
    from trimesh.transformations import translation_matrix as Tm, rotation_matrix as Rm
    G=F@Tm([0,0,MIC_W])@Rm(-np.pi/2,[1,0,0]); yf=54.4; o=MIC_B
    B,R,K=(trimesh.load(f'{SRC}/{k}.stl') for k in('body','ring','lid'))
    board=trimesh.load(SRC+'/display-board.stl'); board.apply_transform(F@Tm([0,0,-2.4-2.03]))
    spk=U(cyl(SPK_R,8,12,*SPK),cyl(SPK_R-2.5,11.9,20,*SPK),cyl(14,19.9,28,*SPK))
    amp=U(bx(-9,9,AMP[1]-9.5,AMP[1]+9.5,8.2,9.8),bx(-5,5,AMP[1]+2,AMP[1]+9,9.7,17),bx(-3,3,AMP[1]-5,AMP[1]+1,9.7,11))
    mic=U(cyl(MIC_D/2,28.1+o,29.7+o,M=G),bx(-2.4,2.4,-1.8,1.8,26.9+o,28.2+o,M=G),*[cyl(.4,20+o,28.2+o,x,y,M=G,s=12) for x in(-2.54,0,2.54) for y in(-4.6,4.6)])
    Z,E=USB_Z,USB_EAR
    def ear(s): q=cyl(1.6,-6,6,s=32); q.apply_transform(Rm(np.pi/2,[1,0,0])); q.apply_translation([s*E,yf,Z]); return q
    usb=D(U(bx(-5.6,5.6,yf-5,yf+3,Z-2.7,Z+2.7),bx(-12,12,yf+.02,yf+2.5,Z-4,Z+4)),bx(-4.3,4.3,yf-3,yf+5,Z-1.4,Z+1.4),ear(-1),ear(1))
    def screw(): return D(U(cyl(1.5,0,10,s=32),cyl(2.9,-2.2,0,s=48)),bx(-2,2,-.35,.35,-3,-1.2),bx(-.35,.35,-2,2,-3,-1.2))
    sc=[]
    for q in np.radians([45,135,225,315]): m=screw(); m.apply_translation([BOSS_R*np.cos(q),BOSS_R*np.sin(q),5]); sc.append(m)
    su=[]
    for s in(-1,1): m=screw(); m.apply_transform(Rm(np.pi/2,[1,0,0])); m.apply_translation([s*E,yf+2.6,Z]); su.append(m)
    return dict(body=B,ring=R,lid=K,display=board,speaker=spk,amp=amp,mic=mic,usb=usb,lid_screws=sc,usb_screws=su),dict(G=G,yf=yf)
P,info=parts(); G=info['G']; C=lambda a,b=0,e=0:c+n*a+u*b+v*e
MW,MB=MIC_W,28.9+MIC_B        # top face of the mic board (b)
W='#ffffff'; GR='#e9e9e9'; DG='#bdbdbd'; BK='#1a1a1a'; HL='#e3c3a6'   # HL: the part added in that step
def T(m,d): m=m.copy(); m.apply_translation(d); return m
def pd(m): return pv.PolyData(np.asarray(m.vertices),np.c_[np.full(len(m.faces),3),m.faces].ravel())
def draw(name,items,view,up=(0,0,1),size=(1500,1500),margin=1.06,marks={},lw=3):
    """Renders normals, part ids and flat colors off-screen, turns their edges into ink lines, adds two-step shading."""
    ss=2; w,h=size[0]*ss,size[1]*ss; view=np.array(view,float); view/=np.linalg.norm(view); up=np.array(up,float); rt=np.cross(up,view); rt/=np.linalg.norm(rt); up=np.cross(view,rt)
    V=np.vstack([m.vertices for m,_ in items]); X=V@rt; Y=V@up; cx,cy=(X.max()+X.min())/2,(Y.max()+Y.min())/2; sc=max((Y.max()-Y.min())/2,(X.max()-X.min())/2*h/w)*margin; foc=rt*cx+up*cy+view*(V@view).mean()
    def shot(mode):
        p=pv.Plotter(off_screen=True,window_size=(w,h)); p.set_background('white')
        for i,(m,col) in enumerate(items):
            q=pd(m)
            if mode=='n': q=q.compute_normals(split_vertices=True,feature_angle=32,auto_orient_normals=False); q['rgb']=((q['Normals']*.5+.5)*255).astype(np.uint8); p.add_mesh(q,scalars='rgb',rgb=True,lighting=False)
            elif mode=='i': p.add_mesh(q,color=[((i+1)*37%255)/255,((i+1)*91%255)/255,((i+1)*53%255)/255],lighting=False)
            else: p.add_mesh(q,color=col,lighting=False)
        p.camera.position=foc+view*600; p.camera.focal_point=foc; p.camera.up=up; p.camera.parallel_projection=True; p.camera.parallel_scale=sc; p.camera.clipping_range=(50,1200)
        im=p.screenshot(return_img=True).astype(np.int16); d=p.get_image_depth(fill_value=np.nan) if mode=='n' else None; p.close(); return im,d
    N,dep=shot('n'); ID,_=shot('i'); COL,_=shot('c'); dep=np.nan_to_num(dep,nan=-2000.)
    E=np.zeros(dep.shape,bool); px=2*sc/h
    nn=N/127.5-1; bl=np.dstack([gaussian_filter(nn[...,k],15) for k in range(3)]); bl/=np.maximum(np.linalg.norm(bl,axis=2,keepdims=True),1e-6); E2=np.zeros(dep.shape,bool)
    for ax in(0,1):
        a=np.roll(nn,-1,ax); dot=(nn*a).sum(2)/np.maximum(np.linalg.norm(nn,axis=2)*np.linalg.norm(a,axis=2),1e-6)
        dd=np.abs(dep-np.roll(dep,-1,ax)); E2|=dot<.86; E|=((dd>max(1.2,14*px))|(np.abs(ID-np.roll(ID,-1,ax)).sum(2)>0))
    E=remove_small_objects(binary_closing(E|E2,np.ones((3,3)),iterations=2),max_size=60,connectivity=2); E[0]=E[-1]=0; E[:,0]=E[:,-1]=0; E=maximum_filter(E,size=lw)
    L=np.array([-.45,-.55,.7]); L=rt*L[0]*-1+up*.65+view*.6; L/=np.linalg.norm(L); sh=(bl@L); mask=dep>-1999; tone=np.where(sh<.12,.86,np.where(sh<.42,.94,1.));
    out=COL*np.where(mask,tone,1.)[...,None]; out[E]=18; im=Image.fromarray(out.clip(0,255).astype(np.uint8)).resize(size,Image.LANCZOS); im.save(OUT+'/'+name+'.png')
    pr=lambda q:[round(float((np.dot(q,rt)-cx)/(sc*w/h)*.5+.5)*100,2),round(float(.5-(np.dot(q,up)-cy)/sc*.5)*100,2)]
    M[name]={k:pr(np.array(q,float)) for k,q in marks.items()}; print(name)
M={}
def disc(r,a,x,y,h=.15): return cyl(r,a-h,a,x,y,M=F,s=48)
def face(off=0):
    """The smiley on the screen: white disc, eyes, mouth; off moves it along the face normal."""
    L=[(disc(16.9,-2.36,0,0),W)]
    for s in(-1,1): L+=[(disc(5.2,-2.1,s*6.6,3.8),W),(disc(2.8,-1.9,s*6,3.2),BK)]
    q=np.linspace(0,np.pi,40); from shapely.geometry import Polygon
    m=trimesh.creation.extrude_polygon(Polygon(np.c_[9*np.cos(q),-4.6-7*np.sin(q)]),.2); m.apply_translation([0,0,-2.1]); m.apply_transform(F); L.append((m,W))
    return [(T(a,n*off),b) for a,b in L]
B,R,K=P['body'],P['ring'],P['lid']; scr,spk,amp,mic,usb=P['display'],P['speaker'],P['amp'],P['mic'],P['usb']; vk,vu=P['lid_screws'],P['usb_screws']
half=I(B,bx(-90,0,-90,90,-5,140)); hR=I(R,bx(-90,0,-90,90,-5,140)); hK=I(K,bx(-90,0,-90,90,-5,140))
front=(-.55,-1,.38); ASM=[(B,W),(R,W),(scr,GR)]
draw('cover',ASM+face(),(-.42,-1,.25),size=(1800,1700))
draw('front',ASM+face(),(0,-1,.12),size=(1200,1200))
# single parts
draw('part_body',[(B,W)],(-.5,-1,.35),size=(900,900)); draw('part_ring',[(R,W)],(-.5,-1,-.1),size=(700,700)); draw('part_lid',[(K,W)],(-.5,-1,.9),size=(900,700))
draw('part_display',[(scr,GR)]+face(),(-.35,-1,.35),size=(700,700))
draw('display_back',[(scr,W)],-n,up=v,size=(1500,1500),lw=2,marks={'p%d'%i:C(-2.4-2.03-6.1,-5.5+(i-1)*1.0,12.8) for i in range(1,13)}|{'reset':C(-9.9,-10.95,10.6),'boot':C(-9.9,10.95,10.6),'battery':C(-9,-15.2,.4),'usb':C(-10,0,-21.8)})
draw('part_speaker',[(spk,W)],(-.5,-1,.8),size=(600,600)); draw('part_amp',[(amp,W)],(-.5,-1,1.1),size=(600,600)); m0=mic.copy(); m0.apply_transform(np.linalg.inv(G)); draw('part_mic',[(m0,W)],(-.5,-1,-.9),up=(0,0,-1),size=(600,600))
draw('part_usb',[(usb,W)],(.6,1,.5),size=(600,450)); draw('part_screw',[(vk[0],W)],(-.5,-1,-.35),size=(300,600))
# exploded view
dn=lambda k:np.array([0,0,-k]); ex=ASM[:1]+[(T(scr,n*34),GR)]+face(34)+[(T(R,n*62),W),(T(spk,dn(52)),GR),(T(amp,dn(52)),GR),(T(K,dn(82)),W)]+[(T(s,dn(108)),W) for s in vk]+[(T(usb,[0,38,0]),GR)]+[(T(s,[0,62,0]),W) for s in vu]+[(T(mic,n*58+v*34),GR)]
draw('exploded',ex,(-1,-.62,.28),size=(1700,2000),marks=dict(body=[0,0,118],display=C(34,-19,0),ring=C(62,-24,0),speaker=[-20,-6,-30],amp=[-9,30,-40],lid=[-46,0,-76],screw=[-30,-30,-112],usb=[0,97,27],usb_screw=[-9,122,25],mic=C(58+MW,-7,MB+34),
  a1=C(2),a1b=C(27),a2=C(36),a2b=C(60),l1=[0,-6,4],l2=[0,-6,-22],l3=[0,-6,-46],l4=[0,-6,-72],u1=[0,64,25],u2=[0,92,25]))
# assembly steps
draw('step_mic',[(half,W),(T(mic,n*62-v*MB),HL)],(1,-.35,.12),size=(1700,1400),marks=dict(m0=C(62+MW,0,0),m1=C(6,0,0),m2=C(MW,0,0),m3=C(MW,0,MB-3.9),hole=C(MW,0,27.3),mic=C(62+MW,0,7)))
draw('step_mic_side',[(half,W),(mic,HL)],(1,0,0),size=(1100,1100),marks=dict(mic=C(MW,0,MB-1),hole=C(MW,0,27.3)))
draw('step_face',[(B,W),(T(scr,n*38),HL)]+face(38)+[(T(R,n*72),HL)],(-1,-.75,.3),size=(1700,1400),marks=dict(s=C(36),b=C(6),r=C(70),r2=C(44),display=C(38,0,19),ring=C(72,0,24)))
draw('step_usb',[(B,W),(T(usb,[0,34,0]),HL)]+[(T(s,[0,66,0]),HL) for s in vu],(.75,1,.35),size=(1700,1400),marks=dict(u=[0,90,25],u2=[0,64,25],s1=[-9,112,25],s2=[-9,98,25],hole=[0,57,25]))
draw('step_lid',[(K,W),(T(spk,[0,0,34]),HL),(T(amp,[0,0,26]),HL)],(-.75,-.8,.75),size=(1500,1500),marks=dict(sp1=[0,-6,42],sp2=[0,-6,21],am1=[0,30,33],am2=[0,30,14],speaker=[-20,-6,50],amp=[9,30,38]))
flip=lambda m:(lambda q:(q.apply_transform(trimesh.transformations.rotation_matrix(np.pi,[0,1,0])),q)[1])(m.copy())
draw('step_close',[(flip(x),y) for x,y in [(B,W),(R,W),(scr,GR),(T(K,[0,0,-34]),HL),(T(spk,[0,0,-34]),GR),(T(amp,[0,0,-34]),GR)]+[(T(s,[0,0,-62]),HL) for s in vk]],(-.5,-1,.75),size=(1500,1700),marks=dict(l1=[0,0,28],l2=[0,0,6],screw=[-30*-1,-30,66]))
draw('section',[(half,W),(hR,W),(hK,W),(scr,GR),(spk,GR),(amp,GR),(mic,GR),(usb,GR)],(1,0,0),size=(1700,1600),marks=dict(display=C(-9,0,0),speaker=[0,-6,20],amp=[0,36,13],mic=C(MW,0,MB-1),usb=[0,58,25],lid=[0,44,6.5],ring=C(0,0,21),hole=C(MW,0,27.3)))
draw('back',[(B,W),(usb,GR)]+[(s,W) for s in vu],(.5,1,.3),size=(1100,1100),marks=dict(usb=[0,60,25]))
json.dump(M,open(OUT+'/markers.json','w'))
