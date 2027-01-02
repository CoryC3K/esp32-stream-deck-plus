from host import *
L=json.load(open(os.path.join(HERE,'test_layout.json')))
# --- packets match the python-elgato-streamdeck library byte for byte
import importlib
from StreamDeck.Devices.StreamDeckPlus import StreamDeckPlus as P
class Dev:
    def __init__(s): s.w=[]
    def write(s,b): s.w.append(bytes(b))
    def write_feature(s,b): s.w.append(bytes(b))
p=P.__new__(P); p.device=Dev(); jpg=bytes(range(256))*13
for n in (1,1015,1016,1017,2032,3300,16,1008,1009):
    p.device.w=[]; p.set_key_image(5,jpg[:n]); buf=(C.c_uint8*1024)(); out=[];k=0
    while lib.sim_key_page(buf,5,jpg,n,k): out.append(bytes(buf));k+=1
    assert out==p.device.w,n
    p.device.w=[]; p.set_touchscreen_image(jpg[:n],600,0,200,100); out=[];k=0
    while lib.sim_strip_page(buf,600,200,jpg,n,k): out.append(bytes(buf));k+=1
    assert out==p.device.w,n
print('packets ok')
# --- descriptors: normal, oversized, junk
def cfg(i,o,cls=3): 
    b=bytes([9,4,0,0,2,cls,0,0,0, 9,0x21,0x11,1,0,1,0x22,0,1, 7,5,0x81,3,i&255,i>>8,1, 7,5,2,3,o&255,o>>8,1]); return bytes([9,2,(len(b)+9),0,1,1,0,0x80,250])+b
def pipes(b,first=0): a=(C.c_uint8*len(b)).from_buffer_copy(b); r=(C.c_int*5)(); return lib.sim_pipes(a,len(b),r,first),list(r),bytes(a)
assert pipes(cfg(64,64))[:2]==(1,[0,0x81,2,64,64]); assert pipes(cfg(512,1024))[:2]==(1,[0,0x81,2,512,64]); assert pipes(cfg(512,1024))[2][-3:-1]==b'\x40\0'
# As sent by a real first Stream Deck: it wants its 512-byte packets, the other direction is cut to 64.
first=bytes.fromhex('09022900010100e0c8 0904000002030000 00 092111010001220b01 07058103000201 07050203000201')
assert pipes(first,1)[:2]==(1,[0,0x81,2,64,512]); assert pipes(first)[:2]==(1,[0,0x81,2,512,64])
assert not pipes(cfg(64,64,8))[0]; assert not pipes(cfg(64,64)[:20])[0]; assert not pipes(b'\0\0')[0]
print('descriptors ok')
# --- offline logic
for bad in ('{','{}','{"pages":[{"id":"a","keys":[{"type":"entity","entity":"nope"}]}]}','{"pages":[{"id":"a","keys":[{"type":"page","page":"zz"}]}]}','{"pages":[{"id":"a"},{"id":"a"}]}'):
    e=lib.sim_layout(bad.encode()).decode(); assert e; print('  refused:',e)
d=Deck(L); d.run(); assert d.bright==[70]
def login(d,states):
    d.text({'type':'auth_required'}); assert d.sent[-1]=={'type':'auth','access_token':'x'}
    d.text({'type':'auth_ok'}); s=d.sent[-1]; assert s['type']=='subscribe_entities'; d.text({'id':s['id'],'type':'result','success':True}); d.sub=s['id']
    d.text({'id':s['id'],'type':'event','event':{'a':{k:{'s':v[0],'a':v[1]} for k,v in states.items()}}}); d.run(); d.sent.clear()
C_={'supported_color_modes':['color_temp','hs']}
S={}
for pg in L['pages']:
    for k in pg['keys']:
        if k and k.get('entity'): S[k['entity']]=('off',{'friendly_name':'x'})
    for x in pg['dials']:
        if x: S[x['entity']]=('off',dict(C_,brightness=None,friendly_name='x'))
S['light.all_lamps']=('on',dict(C_,brightness=160)); S['light.kitchen']=('on',dict(C_,brightness=160)); S['switch.fence_lights']=('on',{}); del S['switch.garden']; S['switch.window_lights']=('unavailable',{})
login(d,S); d.shot().save(HERE+'/out/home.png')
calls=lambda: [(m['domain']+'.'+m['service'],m.get('service_data'),m.get('target',{}).get('entity_id')) for m in d.sent if m['type']=='call_service']
def expect(*c): got=calls(); assert got==list(c),got; d.sent.clear()
d.key(1); expect(('homeassistant.toggle',None,['switch.fence_lights']))
d.key(0); expect(('homeassistant.toggle',None,['light.all_lamps']))
d.key(7); assert calls()[0][0]=='homeassistant.turn_off' and len(calls()[0][2])==10; d.sent.clear()
d.key(0,hold=900); expect(); d.shot().save(HERE+'/out/color.png')
d.key(0); expect(('light.turn_on',{'rgb_color':[255,0,0]},['light.all_lamps'])); d.key(3); expect(('light.turn_on',{'color_temp_kelvin':2700},['light.all_lamps'])); d.key(7); expect()
# dial: throttled, final value always sent
for _ in range(10): d.turn(0,1); d.run(40)
d.run(600); c=calls(); assert 3<=len(c)<=6 and c[-1]==('light.turn_on',{'brightness_pct':93},['light.all_lamps']),c; d.sent.clear()
d.turn(0,-60); d.run(300); expect(('light.turn_on',{'brightness_pct':1},['light.all_lamps']))
# turning never switches a light off or an off light on by turning down; a push does
for _ in range(5): d.turn(0,-9); d.run(300)
expect(); d.turn(0,1); d.run(300); expect(('light.turn_on',{'brightness_pct':4},['light.all_lamps']))
d.turn(3,-4); d.run(600); expect(); d.push(0); expect(('homeassistant.toggle',None,['light.all_lamps'])); d.run(600); expect()
d.turn(3,2); d.run(300); expect(('light.turn_on',{'brightness_pct':6},['light.shelf_strip']))
d.push(1); expect(('homeassistant.toggle',None,['light.kitchen']))
d.touch(1,250); expect(('light.turn_off',None,['light.kitchen'])); d.touch(2,790); expect(('light.turn_on',{'brightness_pct':100},['light.shelf_strip']))
d.touch(3,600,100); d.run(); assert d.status()['page']=='rooms'; d.touch(3,100,600); d.touch(3,100,600); d.run(); assert d.status()['page']=='extras'; d.shot().save(HERE+'/out/extras.png'); d.key(7); assert d.status()['page']=='home'
d.key(5); assert d.status()['page']=='workshop'; d.shot().save(HERE+'/out/workshop.png'); d.key(5); expect(); d.key(7)
d.key(4); d.shot().save(HERE+'/out/rooms.png'); d.key(7)
# the first click goes out at once; while Home Assistant is busy only one command a second does
d.run(9000); d.turn(0,-1); d.run(20); assert len(calls())==1; d.run(9000); d.sent.clear(); d.answer=False; d.due.clear()
for _ in range(15): d.turn(0,-1); d.run(100)
assert len(calls())==2,calls(); d.answer=True; d.run(200); assert len(calls())==3; c=calls()[-1][1]['brightness_pct']; d.run(3000); assert len(calls())==3; d.sent.clear()
d.turn(0,15); d.run(200); assert calls()[-1][1]['brightness_pct']==c+45; d.sent.clear()
# old and in-between brightness reports after a turn never reach the strip
def bri(b,s='on'): d.text({'id':d.sub,'type':'event','event':{'c':{'light.all_lamps':{'+':{'s':s,'a':{'brightness':b}}}}}})
def strip0(): return d.strip.crop((0,0,200,100)).tobytes()
d.run(9000); bri(51); d.run(); d.turn(0,10); d.run(); want=strip0(); seen=set()     # 20% to 50%
for ms,b in ((200,51),(500,60),(800,90),(1100,51),(1500,100),(1900,110),(2400,120),(2900,127)): bri(b); d.run(400); seen.add(strip0()==want)
assert seen=={True}; d.run(9000); assert strip0()==want; d.sent.clear()
d.turn(0,10); d.run(4000); bri(70); d.run(5000); assert strip0()!=want; now=strip0(); bri(71); d.run(); bri(200); d.run(); assert strip0()!=now   # gives up after 8 s, then live again
d.turn(0,-5); d.run(1500); bri(None,'off'); d.run(); off=strip0(); bri(None,'off'); d.run(9000); assert strip0()==off; d.sent.clear()       # switched off elsewhere shows at once
bri(160); d.run()
# colour page: dial 1 whites, dials 2-4 red, green, blue
def state(**a): d.text({'id':d.sub,'type':'event','event':{'c':{'light.all_lamps':{'+':{'s':'on','a':a}}}}}); d.run()
d.run(2500); rgb=lambda *c: ('light.turn_on',{'rgb_color':list(c)},['light.all_lamps'])
state(rgb_color=[255,100,0],brightness=160); d.key(0,hold=900); expect(); d.shot().save(HERE+'/out/color.png')
d.turn(3,10); d.run(300); expect(rgb(255,100,50))
state(rgb_color=[255,99,49]); d.turn(1,-11); d.run(300); expect(rgb(255,128,64))          # own mix kept (200,100,50), sent at full scale
for _ in range(10): d.turn(2,-1); d.run(40)
d.run(400); c=calls(); assert 3<=len(c)<=6 and c[-1]==rgb(255,64,64),c; d.sent.clear()
d.turn(2,-99); d.turn(3,-99); d.run(300); expect(rgb(255,0,0)); d.turn(1,-99); d.run(300); expect(rgb(255,0,0)); d.turn(1,-1); d.run(300); expect()
d.turn(2,60); d.push(2); expect(('homeassistant.toggle',None,['light.all_lamps'])) ; d.run(400); expect()
d.turn(0,-99); d.run(300); expect(('light.turn_on',{'color_temp_kelvin':2000},['light.all_lamps']))
d.key(3); expect(('light.turn_on',{'color_temp_kelvin':2700},['light.all_lamps'])); state(rgb_color=[255,167,89]); d.turn(1,-1); d.run(300); expect(rgb(255,170,91))
d.turn(3,99); d.run(20); d.sent.clear(); d.turn(3,-99); d.key(7); assert calls()==[rgb(255,170,0)],calls(); d.sent.clear()   # leaving sends the last value
# a light that is off has no colour yet
d.text({'id':d.sub,'type':'event','event':{'c':{'light.all_lamps':{'+':{'s':'off','a':{'brightness':None,'rgb_color':None}}}}}}); d.run(); d.key(0,hold=900); d.turn(2,-3); d.run(300); expect(); d.turn(2,4); d.run(300); expect(rgb(0,255,0)); d.shot().save(HERE+'/out/mix.png'); d.key(7); d.sent.clear()
# state diff with removed attribute
d.run(2500); d.text({'id':d.sub,'type':'event','event':{'c':{'light.all_lamps':{'+':{'s':'off'},'-':{'a':['brightness']}}}}}); d.run()
d.text({'id':77,'type':'result','success':False,'error':{'code':'x','message':'Entity is read only'}}); d.run(); d.shot().save(HERE+'/out/toast.png'); d.run(4200)
# offline: brief drop is silent, long one says so, commands are refused
d.text('garbage'); lib.sim_drop(); d.run(3000); a=d.strip.tobytes(); d.run(2000); assert a!=d.strip.tobytes(); d.shot().save(HERE+'/out/offline.png'); d.key(1); expect(); d.run(3000)
login(d,S); d.run(); assert d.status()['ha']=='ready'
# hold-only key, idle dimming
l=json.loads(json.dumps(L)); l['idle_minutes']=1; l['pages'][0]['keys'][0]={'type':'entity','entity':'cover.garage','hold':True}; l['pages'][0]['dials'][2]={'entity':'deck.brightness','step':5}
d.layout(l); assert [m['type'] for m in d.sent][-2:]==['unsubscribe_events','subscribe_entities']; s=d.sent[-1]['id']; d.text({'id':s,'type':'event','event':{'a':{'cover.garage':{'s':'closed','a':{'friendly_name':'Garage'}}}}}); d.run(); d.sent.clear()
d.key(0); expect(); d.key(0,hold=900); expect(('cover.toggle',None,['cover.garage']))
d.turn(2,2); d.run(); assert d.bright[-1]==80; d.run(61000); assert d.bright[-1]==0; d.key(1); expect(); assert d.bright[-1]==80; d.key(1); assert len(calls())==1
# thermostat
T='climate.t5'; l['idle_minutes']=0; l['pages'][0]['dials'][3]={'entity':T}; d.layout(l); d.sub=d.sent[-1]['id']; d.run()
def tstat(new=False,state='heat',**a):
    a=dict(dict(hvac_action='heating',current_temperature=71,temperature=71,target_temp_low=None,target_temp_high=None,min_temp=50,max_temp=90),**a)
    d.text({'id':d.sub,'type':'event','event':{'a':{T:{'s':state,'a':a}}} if new else {'c':{T:{'+':{'s':state,'a':a}}}}}); d.run()
def tile(): return d.strip.crop((600,0,800,100)).copy()
def t_calls(*c): expect(*[('climate.set_temperature',{'temperature':x},[T]) for x in c])
tiles=[]; tstat(True); d.sent.clear()
a=tile().tobytes(); d.run(600); assert tile().tobytes()!=a                     # moves while heating
for _ in range(4): d.turn(3,1); d.run(200)
expect(); d.run(900); t_calls(75); tstat(temperature=71); tiles.append(tile()); tstat(temperature=75); d.run(3000)          # one command, old report ignored
d.push(3); d.touch(1,700); d.touch(2,700); d.run(1000); expect()                  # a bump does nothing
d.turn(3,99); d.run(1000); t_calls(90); tstat(temperature=90); d.turn(3,1); d.run(1000); expect(); d.run(3000)
tstat(hvac_action='idle',temperature=68,current_temperature=70); tiles.append(tile()); a=tiles[-1].tobytes(); d.run(2000); assert tile().tobytes()==a     # still when idle
tstat(state='cool',hvac_action='cooling',temperature=70,current_temperature=76); d.run(1000); tiles.append(tile())
tstat(state='off',hvac_action='off',temperature=None); tiles.append(tile()); d.turn(3,2); d.run(1000); expect()
tstat(state='heat',hvac_action=None,temperature=20.5,current_temperature=19.4,min_temp=7,max_temp=30); d.turn(3,1); d.run(1000); t_calls(21); d.turn(3,1); d.run(1000); t_calls(21.5); tiles.append(tile())
tstat(state='unavailable'); d.run(21000); tiles.append(tile())
o=Image.new('RGB',(620,210),(60,60,60)); [o.paste(t,(5+i%3*205,5+i//3*103)) for i,t in enumerate(tiles)]; o.resize((1240,420)).save(HERE+'/out/tstat.png'); d.sent.clear()
d.text({'type':'auth_invalid','message':'x'}); lib.sim_drop(); d.run(); assert d.status()['ha']=='bad_token'
for n in range(0,14): d.rep([1,2,0,0,3][:n]); 
for t in range(256): lib.sim_report(bytes([1,2,14,0,t]+[255]*9),14,d.now); lib.sim_report(bytes([1,3,14,0,t]+[255]*3),8,d.now)
print('logic ok; key jpeg bytes',[len(v) for k,v in d.jp.items()])
print(Image.open(io.BytesIO(d.jp[0])).size, Image.open(io.BytesIO(d.jp[0])).info.get('progressive'))
# --- light shows: only when the layout sets them up, and the lamps come back afterwards
hold=lambda d,a,b: (d.rep([1,0,8,0]+[int(i==a) for i in range(8)]),d.run(100),d.rep([1,0,8,0]+[int(i in(a,b)) for i in range(8)]),d.run(100),d.rep([1,0,8,0]+[0]*8))
on=dict(C_,brightness=160,color_mode='hs',hs_color=[30,50])
for shows,want in ((None,False),({'hold':8,'colors':5,'lights':['light.kitchen']},True)):
    l=json.loads(json.dumps(L)); l['shows']=shows
    d=Deck(l); d.run(); login(d,dict(S,**{'light.kitchen':('on',on)})); hold(d,7,4); d.run(3000)
    beats=[c for c in calls() if c[0]=='light.turn_on']; assert bool(beats)==want,calls()
    if want:
        d.sent.clear(); d.key(0); d.run(5000); assert calls()==[('light.turn_on',{'hs_color':[30,50],'brightness':160},['light.kitchen'])],calls()
print('light shows ok')
# --- the starter layout works without knowing anyone's devices
l=json.load(open(os.path.join(HERE,'../default_layout.json'))); d=Deck(l); d.run()
d.text({'type':'auth_required'}); d.text({'type':'auth_ok'}); d.run(); assert not any(m['type']=='subscribe_entities' for m in d.sent); d.sent.clear()
d.key(7); expect(); d.key(7,hold=900); expect(('light.turn_off',{'entity_id':'all'},None))
d.turn(3,2); d.run(); assert d.bright[-1]==80; d.key(6); assert d.status()['page']=='more'; d.key(7); assert d.status()['page']=='home'; d.shot().save(HERE+'/out/starter.png')
print('starter layout ok')

# --- a dial that turns through the rainbow
T='light.kitchen'; l=json.loads(json.dumps(L)); l['pages'][0]['dials'][2]={'entity':T,'label':'Table lamp','step':3,'mode':'color'}
def fresh(a,state='on'):
    d=Deck(l); d.run(); login(d,dict(S,**{T:(state,a)})); return d
def rep(d,s='on',**a): d.text({'id':d.sub,'type':'event','event':{'c':{T:{'+':{'s':s,'a':a}}}}}); d.run()
hs=lambda h: ('light.turn_on',{'hs_color':[h,100]},[T])
tl=lambda: d.strip.crop((400,0,600,100)).copy()
d=fresh(dict(C_,brightness=160,color_mode='hs',hs_color=[120,80])); tiles=[tl()]
d.turn(2,1); d.run(300); expect(hs(126)); d.turn(2,-2); d.run(300); expect(hs(114))
d.turn(2,-20); d.run(300); expect(hs(354)); tiles.append(tl()); d.turn(2,2); d.run(300); expect(hs(6))      # wraps both ways
want=tl().tobytes(); rep(d,hs_color=[114,100]); d.run(500); assert tl().tobytes()==want                     # an old report is ignored
rep(d,hs_color=[6,100]); d.run(3000); assert tl().tobytes()==want; rep(d,hs_color=[240,100]); assert tl().tobytes()!=want; tiles.append(tl())
for _ in range(60): d.turn(2,1); d.run(40)                                                                # one full circle
d.run(400); c=calls(); assert c[-1]==hs(240) and 15<=len(c)<=30,len(c); assert len({x[1]['hs_color'][0] for x in c})>12; d.sent.clear()
d.turn(1,1); d.run(300); assert calls()==[('light.turn_on',{'brightness_pct':66},[T])],calls(); d.sent.clear()  # its brightness dial still dims
d.turn(2,1); d.run(20); d.sent.clear(); d.turn(2,1); d.push(2); d.run(1500); expect(('homeassistant.toggle',None,[T]))   # no late colour after a push
rep(d,'off',brightness=None,hs_color=None,color_mode=None); d.run(9000); tiles.append(tl()); d.turn(2,1); d.run(300); assert calls()[-1][1]['hs_color'][0]==258-6,calls(); d.sent.clear()
rep(d,'on',brightness=160,color_mode='color_temp',hs_color=[28,60]); d.run(9000); tiles.append(tl()); d.touch(1,500); expect(('light.turn_off',None,[T]))
d=fresh({'supported_color_modes':['brightness'],'brightness':100}); d.turn(2,3); d.run(500); expect(); tiles.append(tl())
o=Image.new('RGB',(620,210),(60,60,60)); [o.paste(t,(5+i%3*205,5+i//3*103)) for i,t in enumerate(tiles)]; o.resize((1240,420)).save(HERE+'/out/hue.png')
print('color dial ok')

# --- a dial that turns from warm to cool white
l['pages'][0]['dials'][2]['mode']='white'
W=dict(C_,brightness=160,min_color_temp_kelvin=2200,max_color_temp_kelvin=6500); k=lambda x: ('light.turn_on',{'color_temp_kelvin':x},[T])
d=fresh(dict(W,color_mode='color_temp',color_temp_kelvin=2700,hs_color=[28,60])); tiles=[tl()]
d.turn(2,1); d.run(300); expect(k(2850)); d.turn(2,-9); d.run(300); expect(k(2200)); tiles.append(tl()); d.turn(2,-1); d.run(300); expect()
want=tl().tobytes(); rep(d,color_temp_kelvin=2700); assert tl().tobytes()==want; rep(d,color_temp_kelvin=2202); d.run(3000)
d.turn(2,60); d.run(300); expect(k(6500)); tiles.append(tl()); rep(d,color_temp_kelvin=6535); d.run(3000); d.turn(2,-1); d.run(300); expect(k(6350))
d.turn(2,-1); d.run(20); d.sent.clear(); d.turn(2,-1); d.push(2); d.run(1500); expect(('homeassistant.toggle',None,[T]))
rep(d,color_mode='hs',color_temp_kelvin=None,hs_color=[240,100]); d.run(9000); tiles.append(tl()); d.turn(2,1); d.run(300); assert 'color_temp_kelvin' in calls()[0][1]; d.sent.clear()
rep(d,'off',brightness=None,color_mode=None,color_temp_kelvin=None); d.run(9000); tiles.append(tl())
d=fresh({'supported_color_modes':['hs'],'color_mode':'hs','hs_color':[1,99],'brightness':9}); d.turn(2,3); d.run(500); expect(); tiles.append(tl())
o=Image.new('RGB',(620,210),(60,60,60)); [o.paste(t,(5+i%3*205,5+i//3*103)) for i,t in enumerate(tiles)]; o.resize((1240,420)).save(HERE+'/out/white.png')
print('white dial ok')

# --- holding a dial goes through brightness, whites and colours
def holdd(d,i,ms=900): v=[0]*4;v[i]=1; d.rep([1,3,5,0,0]+v); d.run(ms); d.rep([1,3,5,0,0]+[0]*4); d.run(60)
def kind(d,n=1): d.turn(2,n); d.run(300); c=calls(); d.sent.clear(); return list(c[0][1])[0] if c else None
del l['pages'][0]['dials'][2]['mode']; A=dict(W,color_mode='color_temp',color_temp_kelvin=3000,hs_color=[28,60])
d=fresh(A); tiles=[tl()]; seen=[]
for _ in range(4):
    seen.append(kind(d)); holdd(d,2); expect(); tiles.append(tl())                                         # a hold never switches the light
assert seen==['brightness_pct','color_temp_kelvin','hs_color','brightness_pct'],seen
a=tl().tobytes(); d.run(1700); assert tl().tobytes()!=a                                                      # the name goes away again
holdd(d,2,5000); assert kind(d)=='hs_color'                                                                  # one step however long it is held
holdd(d,2,200); expect(('homeassistant.toggle',None,[T]))                                                    # a short push still switches
v=[0,0,1,0]; d.rep([1,3,5,0,0]+v); expect(); d.turn(2,3); d.run(100); expect(); d.rep([1,3,5,0,0]+[0]*4); expect(('homeassistant.toggle',None,[T]))
holdd(d,1); assert kind(d)=='hs_color'; d.turn(1,1); d.run(300); assert list(calls()[0][1])==['color_temp_kelvin']; d.sent.clear()   # each dial has its own mode
d.rep([1,3,5,0,0]+v); d.run(100); d.touch(3,600,100); d.run(900); d.rep([1,3,5,0,0]+[0]*4); d.run(); expect()        # page changed meanwhile
d=fresh({'supported_color_modes':['color_temp'],'color_mode':'color_temp','color_temp_kelvin':3000,'brightness':99}); seen=[]
for _ in range(3): seen.append(kind(d)); holdd(d,2); d.sent.clear()
assert seen==['brightness_pct','color_temp_kelvin','brightness_pct'],seen
d=fresh({'supported_color_modes':['brightness'],'brightness':100}); holdd(d,2); expect(('homeassistant.toggle',None,[T])); assert kind(d)=='brightness_pct'
o=Image.new('RGB',(620,210),(60,60,60)); [o.paste(t,(5+i%3*205,5+i//3*103)) for i,t in enumerate(tiles)]; o.resize((1240,420)).save(HERE+'/out/cycle.png')
print('hold to cycle ok')
# a dial whose push controls another device than turning does, like a PC with its volume and its player apart
V='media_player.pc_audio'; Q='media_player.pc'
l=json.loads(json.dumps(L)); l['shows']=None; l['pages'][0]['dials']=[{'entity':V,'label':'TV','push':Q},{'entity':V},{'entity':T,'push':'switch.fan'},{'entity':V,'push':''}]
d=Deck(l); login(d,{V:('on',{'volume_level':.3}),Q:('playing',{}),T:('on',dict(C_,brightness=100)),'switch.fan':('off',{})})
assert Q in d.status()['states'] and 'switch.fan' in d.status()['states']
d.push(0); d.run(300); expect(('media_player.media_play_pause',None,[Q]))
d.push(1); expect(('media_player.media_play_pause',None,[V])); d.push(3); expect(('media_player.media_play_pause',None,[V]))
d.turn(0,2); d.run(300); expect(('media_player.volume_set',{'volume_level':.36},[V]))
d.answer=False; d.turn(0,1); d.run(20); d.turn(0,1); d.push(0); d.answer=True; d.run(1500); c=calls()      # a push doesn't swallow the last turn
assert c[-1]==('media_player.volume_set',{'volume_level':.42},[V]) and ('media_player.media_play_pause',None,[Q]) in c,c; d.sent.clear()
d.push(2); expect(('homeassistant.toggle',None,['switch.fan'])); holdd(d,2); expect(); assert kind(d)=='color_temp_kelvin'      # holding still changes the mode
l['pages'][0]['dials'][0]['push']='nope'; assert 'dial 1' in lib.sim_layout(json.dumps(l).encode()).decode()
print('push another device ok')
# --- colour page: whites on dial 1, for lights that have them
l=json.loads(json.dumps(L)); l['shows']=None; l['pages'][0]['keys'][0]={'type':'entity','entity':T}
def page(a,state='on'): d=fresh(a,state); d.key(0,hold=900); expect(); return d
dial=lambda i: d.strip.crop((i*200,0,i*200+200,100)).tobytes()
rgbk=lambda *c: ('light.turn_on',{'rgb_color':list(c)},[T])
d=page(dict(W,color_mode='color_temp',color_temp_kelvin=3000,rgb_color=[255,177,110])); d.shot().save(HERE+'/out/color_white.png')
d.turn(0,2); d.run(300); expect(k(3300)); d.turn(0,-2); d.run(300); expect(k(3000))
d.turn(3,5); d.run(300); expect(rgbk(255,177,135)); rep(d,color_mode='rgb',color_temp_kelvin=None,rgb_color=[255,177,135]); d.run(9000)
d.shot().save(HERE+'/out/color_mixed.png'); was=[dial(i) for i in range(4)]
d.turn(0,1); d.run(300); expect(k(3150)); assert dial(0)!=was[0]                                           # goes on from the last white
rep(d,color_mode='color_temp',color_temp_kelvin=3150,rgb_color=[255,182,118]); d.run(); assert dial(3)!=was[3]     # the colour dials follow
d.turn(3,1); d.run(300); expect(rgbk(255,182,123)); d.run(9000); d.sent.clear()
# whichever was turned last wins, also when Home Assistant is slow
d.answer=False; d.turn(3,1); d.run(20); d.turn(3,1); d.turn(0,1); d.answer=True; d.run(3000); c=calls(); assert 'color_temp_kelvin' in c[-1][1],c; d.sent.clear()
d.run(9000); d.answer=False; d.turn(0,1); d.run(20); d.turn(0,1); d.turn(3,1); d.answer=True; d.run(3000); c=calls(); assert 'rgb_color' in c[-1][1],c; d.sent.clear()
d.run(9000); d.turn(0,1); d.run(20); d.sent.clear(); d.turn(0,1); d.push(0); d.run(1500); expect(('homeassistant.toggle',None,[T]))   # no late white after a push
d=page({'supported_color_modes':['hs'],'color_mode':'hs','hs_color':[1,99],'rgb_color':[255,3,3],'brightness':128}); d.shot().save(HERE+'/out/color_only.png')
d.turn(0,1); d.run(300); expect(('light.turn_on',{'brightness_pct':53},[T]))                                  # no whites: still brightness
d=page({'supported_color_modes':['color_temp'],'color_mode':'color_temp','color_temp_kelvin':3000,'brightness':128})
d.turn(0,1); d.run(300); expect(('light.turn_on',{'brightness_pct':53},[T])); d.turn(1,1); d.run(300); expect()
print('whites on the color page ok')
