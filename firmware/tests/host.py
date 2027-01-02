# Loads the deck logic (built by run.sh) and plays the part of the deck and Home Assistant.
import ctypes as C, json, io, os
from PIL import Image
HERE=os.path.dirname(os.path.abspath(__file__))
A=os.path.join(HERE,'../assets/')
lib=C.CDLL(os.path.join(HERE,'out/deck.so'))
CB=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int,C.POINTER(C.c_uint8),C.c_size_t)
lib.sim_layout.restype=lib.sim_status.restype=C.c_char_p
def rd(f): return open(A+f,'rb').read()
ART=rd('easter.bin')
R,M,I=rd('roboto.ttf'),rd('mdi.ttf'),rd('icons.txt')
class Deck:
    def __init__(s,layout,token='x'):
        s.sent=[];s.answer=True;s.due=[];s.keys={};s.strip=Image.new('RGB',(800,100));s.bright=[];s.logs=[];s.now=100000;s.jp={}
        def cb(k,a,b,d,n):
            d=C.string_at(d,n) if n else b''
            if k==0:
                m=json.loads(d); s.sent.append(m)
                if m['type']=='call_service': s.due.append(m['id'])
            elif k==1: s.keys[a]=Image.open(io.BytesIO(d)).convert('RGB'); s.jp[a]=d
            elif k==2: s.strip.paste(Image.open(io.BytesIO(d)).convert('RGB'),(a,0)); s.jp['s']=d
            elif k==3: s.bright.append(a)
            else: s.logs.append(d.decode())
        s.cb=CB(cb); assert lib.sim_art(ART,len(ART)); assert lib.sim_init(R,M,I,len(I),s.cb,token.encode()); s.layout(layout)
    def layout(s,l):
        e=lib.sim_layout(json.dumps(l).encode()).decode(); assert not e,e
    def text(s,m): m=m if isinstance(m,bytes) else (m if isinstance(m,str) else json.dumps(m)).encode(); lib.sim_text(m,len(m))
    def run(s,ms=100):
        for _ in range(max(1,ms//20)):
            s.now+=20
            if s.answer:
                for i in s.due: s.text({'id':i,'type':'result','success':True})
                s.due.clear()
            while lib.sim_tick(s.now): pass
    def rep(s,b): b=bytes(b).ljust(512,b'\0'); lib.sim_report(b,len(b),s.now)
    def key(s,i,hold=100): 
        k=[0]*8;k[i]=1; s.rep([1,0,8,0]+k); s.run(hold); s.rep([1,0,8,0]+[0]*8); s.run(60)
    def turn(s,i,n): v=[0]*4;v[i]=n&255; s.rep([1,3,5,0,1]+v)
    def push(s,i): v=[0]*4;v[i]=1; s.rep([1,3,5,0,0]+v); s.run(40); s.rep([1,3,5,0,0]+[0]*4)
    def touch(s,t,x,x2=0): s.rep([1,2,14,0,t,0]+[x&255,x>>8,50,0]+[x2&255,x2>>8,50,0])
    def shot(s):
        im=Image.new('RGB',(800,460),(34,34,34))
        for i,k in s.keys.items(): im.paste(k,(40+(i%4)*200,30+(i//4)*150))
        im.paste(s.strip,(0,350)); return im
    def status(s): return json.loads(lib.sim_status())
