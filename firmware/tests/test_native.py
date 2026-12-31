# The connection that makes the deck show up in Home Assistant by itself (ESPHome's native API), without Home Assistant.
from host import *
import struct
lib.nat_take.restype=C.c_size_t
lib.nat_feed.argtypes=[C.c_char_p,C.c_size_t]
def vi(v):
    o=b''
    while v>127: o+=bytes([v&127|128]); v>>=7
    return o+bytes([v])
def rdvi(b,i):
    v=s=0
    while True:
        v|=(b[i]&127)<<s; s+=7; i+=1
        if not b[i-1]&128: return v,i
def msg(t,b=b''): return b'\0'+vi(len(b))+vi(t)+b
def out():
    buf=C.create_string_buffer(8192); n=lib.nat_take(buf,8192); b=buf.raw[:n]; i=0; r=[]
    while i<len(b):
        assert b[i]==0; n,i=rdvi(b,i+1); t,i=rdvi(b,i); e=i+n; f={}
        while i<e:
            k,i=rdvi(b,i)
            if k&7==0: v,i=rdvi(b,i)
            elif k&7==2: n,i=rdvi(b,i); v=b[i:i+n].decode(); i+=n
            else: assert k&7==5; v=b[i:i+4]; i+=4
            f[k>>3]=f[k>>3]+[v] if isinstance(f.get(k>>3),list) else [f[k>>3],v] if k>>3 in f else v
        assert i==e; r.append((t,f))
    return r
flt=lambda b: struct.unpack('<f',b)[0]
def feed(b): return bool(lib.nat_feed(b,len(b)))
HELLO=msg(1,b'\x0a\x04test\x10\x01\x18\x0a')
got=[]; d=Deck(json.loads(rd('../default_layout.json')))
@CB
def cb(k,a,b,p,n): got.append((k,a))
def fresh():
    out(); lib.nat_open(b'stream-deck-a1b2c3',b'AA:BB:CC:A1:B2:C3')
assert lib.sim_init(R,M,I,len(I),cb,b'x')

fresh(); assert feed(HELLO) and out()==[(2,{1:1,2:10,3:'esp32-stream-deck-plus 1.2.3',4:'stream-deck-a1b2c3'})]
# In one go, and byte by byte.
ask=msg(3)+msg(9)+msg(11)+msg(20)+msg(28,b'\x08\x05')+msg(34)+msg(38)+msg(7)
assert feed(ask); a=out(); assert [t for t,_ in a]==[4,10,17,52,49,12,61,16,16,16,19,36,8],a
fresh(); assert feed(HELLO); out()
for c in ask: assert feed(bytes([c]))
assert out()==a
info=a[1][1]; assert info[2]=='stream-deck-a1b2c3' and info[3]=='AA:BB:CC:A1:B2:C3' and info[10]==80 and info[4]=='1.2.3' and 8 not in info
scr,pag,num,sen,but,sig,sta,err=(x[1] for x in a[2:10]); assert flt(num[6])==5 and flt(num[7])==100 and len({x[1][2] for x in a[2:10]})==8
assert [x[3] for x in (scr,pag,sig,sta,err)]==['Screen','Page','Wi-Fi signal','Last restart','USB errors'] and pag[6]==['Home','Lamps','Lamps (2)']

# States: all at once, then only what changed, and only once it has settled.
F=lambda v: struct.pack('<f',v)
st=dict(b=70,deck=1,screen=1,page=0,rev=7,rssi=-60,err=0,started=0); t=[5000]
def up(ms=250,**k): st.update(k); t[0]+=ms; assert lib.nat_update(*st.values(),t[0]); return out()
assert up()==[(50,{1:num[2],2:F(70)}),(21,{1:sen[2],2:1}),(26,{1:scr[2],2:1}),(53,{1:pag[2],2:'Home'}),(25,{1:sig[2],2:F(-60)}),(25,{1:err[2]}),(25,{1:sta[2],3:1})]
for b in (70,72,74,76): assert up(b=b)==[]
assert up()==[(50,{1:num[2],2:F(76)})]
up(deck=0); assert up()==[(21,{1:sen[2]})] and up()==[]
up(screen=0,page=2); assert up()==[(26,{1:scr[2]}),(53,{1:pag[2],2:'Lamps (2)'})]
up(started=1800000000); assert up()==[(25,{1:sta[2],2:F(1800000000)})]
# The signal and the errors wait for their minute, also when something else goes out before.
up(rssi=-70,err=3); assert up()==[]; up(b=50); assert up()==[(50,{1:num[2],2:F(50)})]
up(60000); assert up()==[(25,{1:sig[2],2:F(-70)}),(25,{1:err[2],2:F(3)})]
up(rssi=-71); assert up()==[]
st['rev']=8; assert not lib.nat_update(*st.values(),t[0]) and out()==[]; st['rev']=7    # other pages: connect again

def number(v,key=num[2]): return msg(51,b'\x0d'+key+b'\x15'+struct.pack('<f',v))
got.clear()
for v in (40,3,500,float('nan'),float('inf')): assert feed(number(v))
assert got==[(5,40),(5,5),(5,100)],got
got.clear(); assert feed(number(50,sen[2])) and feed(msg(62,b'\x0d'+num[2])) and got==[]
assert feed(msg(62,b'\x0d'+but[2])) and got==[(6,0)]
got.clear()
for on in (1,0): assert feed(msg(33,b'\x0d'+scr[2]+(b'\x10\1' if on else b'')))
for n in ('Lamps (2)','Home','Nope',''): assert feed(msg(54,b'\x0d'+pag[2]+b'\x12'+vi(len(n))+n.encode()))
for e in (1800000000,5): assert feed(msg(37,b'\x0d'+struct.pack('<I',e)+b'\x12\3UTC'))
assert got==[(7,1),(7,0),(8,2),(8,0),(9,1800000000)],got
# Nonsense closes the connection, and nothing is read past the end.
got.clear()
for bad in (b'\x0d\x01',b'\x0a\xff\xff\xff\xff\x0f',b'\xff'*12,b'\x0b',b'\x09\x01',b'\x0a'): assert all(feed(msg(t_,bad)) for t_ in (33,37,51,54,62))
assert got==[] and out()==[]
for bad in (b'\x01\0\0',b'GET / HTTP/1.1\r\n',b'\0'+b'\xff'*11,b'\0'+vi(5000)+vi(1),msg(9),msg(20)):
    fresh(); assert not feed(bad),bad; assert out()==[]
fresh(); assert feed(HELLO); out(); assert not feed(msg(5)) and out()==[(6,{})]
assert up()==[]                              # did not subscribe

# The slider moves the same brightness as the deck's own dial, and does not wake a sleeping deck.
l=json.loads(rd('../default_layout.json')); l['idle_minutes']=1; l['idle_brightness']=0
d=Deck(l); d.run(); d.key(0); lib.sim_set_brightness(33); assert d.bright[-1]==33==lib.sim_get_brightness()
d.now+=61000; d.run(); assert d.bright[-1]==0
lib.sim_set_brightness(44); assert d.bright[-1]==0 and lib.sim_get_brightness()==44
d.key(0); assert d.bright[-1]==44

# Switched off in Home Assistant: dark even if the layout only dims, and the first touch only lights it.
on=lambda: bool(lib.sim_screen_on())
for idle,dim in ((0,0),(1,20)):
    l['idle_minutes']=idle; l['idle_brightness']=dim; d=Deck(l); d.run(); d.key(4); b=lib.sim_get_brightness(); assert on() and d.bright[-1]==b
    lib.sim_set_screen(0); assert not on() and d.bright[-1]==0; n=len(d.bright); lib.sim_set_screen(0); lib.sim_set_brightness(b); assert len(d.bright)==n
    d.now+=120000; d.run(); assert d.bright[-1]==0
    d.sent.clear(); d.key(0); assert on() and d.bright[-1]==b and not d.sent
    lib.sim_set_screen(0); d.now+=120000; d.run(); lib.sim_set_screen(1); d.run(); assert on() and d.bright[-1]==b
    d.now+=61000; d.run(); assert d.bright[-1]==(dim if idle else b) and on()     # dimmed is not off
    lib.sim_set_screen(0); d.layout(l); assert on() and d.bright[-1]==b

# Pages. Names are made different, and only new names count as a change.
lib.sim_page_names.restype=C.c_char_p; names=lambda: lib.sim_page_names().decode().splitlines()
l=json.loads(rd('../default_layout.json')); p=l['pages'][0]; p['keys']=[k if k and k['type']!='page' else None for k in p['keys']]
l['pages']=[p]+[{**p,'id':i,'name':n} for i,n in (('a','Lamps'),('b','Lamps'),('c',''),('e','Lamps (2)'))]
d=Deck(l); d.run(); assert names()==[p['name'],'Lamps','Lamps (2)','c','Lamps (2) (2)'],names()
r=lib.sim_pages_rev(); lib.sim_set_page(2); assert lib.sim_page()==2 and d.status()['page']=='b'
for i in (-1,5,99): lib.sim_set_page(i); assert lib.sim_page()==2
d.layout(l); assert lib.sim_pages_rev()==r and lib.sim_page()==2
l['pages'][3]['name']='New'; d.layout(l); assert lib.sim_pages_rev()==r+1
print('native ok')
