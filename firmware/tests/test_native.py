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
            f[k>>3]=v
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
assert feed(ask); a=out(); assert [t for t,_ in a]==[4,10,49,12,61,19,8],a
fresh(); assert feed(HELLO); out()
for c in ask: assert feed(bytes([c]))
assert out()==a
info=a[1][1]; assert info[2]=='stream-deck-a1b2c3' and info[3]=='AA:BB:CC:A1:B2:C3' and info[10]==80 and info[4]=='1.2.3' and 8 not in info
num,sen,but=a[2][1],a[3][1],a[4][1]; assert flt(num[6])==5 and flt(num[7])==100 and len({num[2],sen[2],but[2]})==3

# States: all at once, then only what changed, and only once it has settled.
lib.nat_update(70,1); assert out()==[(50,{1:num[2],2:struct.pack('<f',70)}),(21,{1:sen[2],2:1})]
for b in (70,72,74,76): lib.nat_update(b,1); assert out()==[]
lib.nat_update(76,1); assert out()==[(50,{1:num[2],2:struct.pack('<f',76)})]
lib.nat_update(76,0); lib.nat_update(76,0); assert out()==[(21,{1:sen[2]})]
lib.nat_update(76,0); assert out()==[]

def number(v,key=num[2]): return msg(51,b'\x0d'+key+b'\x15'+struct.pack('<f',v))
got.clear()
for v in (40,3,500,float('nan'),float('inf')): assert feed(number(v))
assert got==[(5,40),(5,5),(5,100)],got
got.clear(); assert feed(number(50,sen[2])) and feed(msg(62,b'\x0d'+num[2])) and got==[]
assert feed(msg(62,b'\x0d'+but[2])) and got==[(6,0)]
# Nonsense closes the connection, and nothing is read past the end.
got.clear()
for bad in (b'\x0d\x01',b'\x0a\xff\xff\xff\xff\x0f',b'\xff'*12,b'\x0b',b'\x09\x01',b'\x0a'): assert feed(msg(51,bad)) and feed(msg(62,bad))
assert got==[] and out()==[]
for bad in (b'\x01\0\0',b'GET / HTTP/1.1\r\n',b'\0'+b'\xff'*11,b'\0'+vi(5000)+vi(1),msg(9),msg(20)):
    fresh(); assert not feed(bad),bad; assert out()==[]
fresh(); assert feed(HELLO); out(); assert not feed(msg(5)) and out()==[(6,{})]
lib.nat_update(50,1); assert out()==[]      # did not subscribe

# The slider moves the same brightness as the deck's own dial, and does not wake a sleeping deck.
l=json.loads(rd('../default_layout.json')); l['idle_minutes']=1; l['idle_brightness']=0
d=Deck(l); d.run(); d.key(0); lib.sim_set_brightness(33); assert d.bright[-1]==33==lib.sim_get_brightness()
d.now+=61000; d.run(); assert d.bright[-1]==0
lib.sim_set_brightness(44); assert d.bright[-1]==0 and lib.sim_get_brightness()==44
d.key(0); assert d.bright[-1]==44
print('native ok')
