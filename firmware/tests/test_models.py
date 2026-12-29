# Every deck without dials, played by the same tests. Checked against the python-elgato-streamdeck library.
from host import *
import importlib
from PIL import ImageDraw
def device(name):
    c=getattr(importlib.import_module('StreamDeck.Devices.'+name),name)
    class Quiet(c):
        def __del__(s): pass
    d=Quiet.__new__(Quiet); d.device=Usb(); return d
class Usb:
    def __init__(s): s.w=[]
    def write(s,b): s.w.append(bytes(b))
    def write_feature(s,b): s.w.append(bytes(b))
V2,XL,MINI='StreamDeckOriginalV2','StreamDeckXL','StreamDeckMini'
MODELS={0x80:V2,0xA5:V2,0x6D:V2,0xB9:V2,0x6C:XL,0x8F:XL,0xBA:XL,0x9A:'StreamDeckNeo',0x63:MINI,0x90:MINI,0xB3:MINI,0xB8:MINI,0x60:'StreamDeckOriginal'}
assert not lib.sim_model(0x86) and not lib.sim_model(0xC6)       # the pedal and the + XL
lib.sim_starter.restype=C.c_char_p
PLUS=open(os.path.join(HERE,'../default_layout.json'),'rb').read()

class Small(Deck):
    def __init__(s,pid,layout=None,login=None):
        assert lib.sim_model(pid); s.pid=pid; s.p=device(MODELS[pid]); s.n=s.p.KEY_COUNT; s.old=s.p.KEY_IMAGE_FORMAT=='BMP'
        super().__init__(layout or json.loads(lib.sim_starter(PLUS)))
        if login is not None: s.login(login)
    def keyrep(s,down,touch=()):
        k=[int(i in down) for i in range(s.n)]
        if s.pid==0x60: k=[k[i//5*5+4-i%5] for i in range(15)]
        if s.old: s.rep([1]+k)
        else: s.rep([1,0,s.n,0]+k+[int(t in touch) for t in (0,1)])
    def key(s,i,hold=100): s.keyrep([i]); s.run(hold); s.keyrep([]); s.run(60)
    def touchkey(s,t): s.keyrep([],[t]); s.run(40); s.keyrep([]); s.run(40)
    def login(s,states):
        s.text({'type':'auth_required'}); s.text({'type':'auth_ok'}); s.sub=next((m['id'] for m in s.sent if m['type']=='subscribe_entities'),0)
        s.text({'id':s.sub,'type':'event','event':{'a':{k:{'s':v[0],'a':v[1]} for k,v in states.items()}}}); s.run(300); s.sent.clear()
    def change(s,e,st,**a): s.text({'id':s.sub,'type':'event','event':{'c':{e:{'+':{'s':st,'a':a}}}}}); s.run()
    def calls(s): c=[(m['domain']+'.'+m['service'],m.get('service_data'),(m.get('target') or {}).get('entity_id')) for m in s.sent if m['type']=='call_service']; s.sent.clear(); return c
    def upright(s,i):                                            # undoes what the library does to pictures for this deck
        im=Image.open(io.BytesIO(s.jp[i])).convert('RGB'); f=s.p.KEY_FLIP
        assert im.size==(s.p.KEY_PIXEL_WIDTH,)*2 and (s.jp[i][:2]==b'BM')==s.old
        if f[1]: im=im.transpose(Image.FLIP_TOP_BOTTOM)
        if f[0]: im=im.transpose(Image.FLIP_LEFT_RIGHT)
        return im.rotate(-s.p.KEY_ROTATION)
    def shot(s):
        px,g,c=s.p.KEY_PIXEL_WIDTH,18,s.p.KEY_COLS; im=Image.new('RGB',(c*(px+g)+g,s.p.KEY_ROWS*(px+g)+g+(58+g if 's' in s.jp else 0)),(38,38,38))
        for i in range(s.n):
            if i in s.jp: im.paste(s.upright(i),(g+i%c*(px+g),g+i//c*(px+g)))
        if 's' in s.jp: im.paste(Image.open(io.BytesIO(s.jp['s'])).rotate(180),(im.width//2-124,im.height-58-g))
        return im
    def save(s,name): s.shot().save(HERE+'/out/%s-%02x.png'%(name,s.pid))

# --- packets
raw=bytes(range(256))*80
for pid in MODELS:
    lib.sim_model(pid); p=device(MODELS[pid]); bmp=p.KEY_IMAGE_FORMAT=='BMP'
    sizes=(p.KEY_PIXEL_WIDTH**2*3+54,) if bmp else (1,1015,1016,1017,2032,6000)
    for key in range(p.KEY_COUNT):
        for n in sizes:
            p.device.w=[]; p.set_key_image(key,raw[:n]); buf=(C.c_uint8*8191)(); out=[]
            while size:=lib.sim_key_page(buf,key,raw,n,len(out)): out.append(bytes(buf)[:size])
            assert out==p.device.w,(hex(pid),key,n)
    for v in (0,37,100):
        p.device.w=[]; p.set_brightness(v); b=(C.c_uint8*32)(); size=lib.sim_brightness(b,v); assert bytes(b)[:size]==p.device.w[0][:size] and size==(17 if bmp else 32),hex(pid)
lib.sim_model(0x9A); p=device('StreamDeckNeo'); p.set_screen_image(raw[:3000]); buf=(C.c_uint8*1024)(); out=[]
while lib.sim_bar_page(buf,raw,3000,len(out)): out.append(bytes(buf))
assert out==p.device.w
print('packets of all models ok')

lib.sim_model(0x80); Small(0x80)          # loads the fonts
lib.sim_message.restype=C.c_char_p
def message(t,d,n): return [k.split('|')[:-1] for k in lib.sim_message(t.encode(),d.encode(),n).decode().split('\n')[:-1]]
for t,d in (('Join Wi-Fi "StreamDeck-Setup", password: streamdeck','Then open http://192.168.4.1 on that phone or computer'),("Wi-Fi password not accepted",'Still trying "An-Extremely Long-Network-Name32". A setup hotspot opens after 2 minutes.'),
            ('Connect Home Assistant from your computer','http://deck.local  or  http://192.168.100.177'),("Can't reach Home Assistant",'No answer from homeassistant.internal.example:8123. Is it running? Still trying.'),('Connecting','W'*20+'é'*12)):
    m=message(t,d,6); assert len(m)<=6,m; print('  ',m)
    assert ''.join(''.join(k) for k in m).replace(' ','')==(t+d).replace(' ',''),m      # nothing is lost
print('messages ok')

L_='light.lamp'; T='climate.hall'; M_='media_player.tv'
COLOR=dict(supported_color_modes=['color_temp','hs'],color_mode='color_temp',color_temp_kelvin=2700,min_color_temp_kelvin=2000,max_color_temp_kelvin=6500,brightness=115,friendly_name='Desk lamp')
STATES={L_:('on',COLOR),T:('heat',dict(friendly_name='Hall',hvac_action='heating',current_temperature=68,temperature=70,min_temp=50,max_temp=90)),M_:('playing',dict(friendly_name='TV',volume_level=0.33)),
        'light.plain':('on',dict(supported_color_modes=['brightness'],brightness=128,friendly_name='Hood')),'switch.fan':('off',dict(friendly_name='Fan'))}
def layout(n):
    ent=lambda e,i,**k: dict(type='entity',entity=e,icon=i,**k)
    adj=lambda e,s,l: dict(type='adjust',entity=e,step=s,label=l)
    keys=[ent(L_,'desk-lamp'),ent(T,'thermostat'),adj(M_,-5,'TV volume'),adj(M_,5,'TV volume'),ent('light.plain','lightbulb'),{'type':'page','page':'two','label':'More','icon':'arrow-right'}]
    keys+=[ent('switch.fan','fan')]*(n-6)
    return {'pages':[{'id':'one','name':'One','keys':keys},{'id':'two','name':'Two','keys':[None]*40}]}
for pid in MODELS:
    # start-up: nothing overflows, every key gets a picture, and the text is all there
    d=Small(pid); d.run(); assert set(range(d.n))<={k for k in d.jp if k!='s'},hex(pid); d.save('boot')
    lib.sim_link(0,1,0,b'',b''); d.run(); d.save('hotspot'); d.key(0); assert not d.sent
    lib.sim_link(1,0,0,b'home',b''); d.run(); d.save('needs-ha')
    # starter layout
    d.login({}); d.save('starter'); d.key(d.n-1); assert not d.calls(); d.save('toast'); d.run(2500); d.key(d.n-1,hold=900); assert d.calls()==[('light.turn_off',{'entity_id':'all'},None)]
    d.key(d.n-2); assert d.status()['page']=='more'; b=d.bright[-1]; d.key(d.n-2); assert d.bright[-1]==b+10; d.key(d.n-3); d.key(d.n-3); assert d.bright[-1]==b-10
    d.save('level'); d.key(d.n-1); assert d.status()['page']=='home'
    # every key reaches its own function
    d=Small(pid,layout(d.n),STATES); m=d.status()['model']; assert (m['cols'],m['rows'],m['dials'])==(d.p.KEY_COLS,d.p.KEY_ROWS,0); d.save('home')
    for i in range(6,d.n): d.key(i); assert d.calls()==[('homeassistant.toggle',None,['switch.fan'])],i
    d.key(0); assert d.calls()==[('homeassistant.toggle',None,[L_])]
    # a page without a way back gets one, except on the Neo with its touch keys
    d.key(5); assert d.status()['page']=='two'; d.key(d.n-1); assert d.status()['page']==('two' if pid==0x9A else 'one')
    if pid==0x9A: d.touchkey(0); assert d.status()['page']=='one'; d.touchkey(1); assert d.status()['page']=='two'; d.touchkey(1)
    # plus and minus on a normal page, also held down
    d.key(3); assert d.calls()==[('media_player.volume_set',{'volume_level':.35},[M_])]; d.save('volume'); d.key(2); d.run(200); assert d.calls()[-1][1]=={'volume_level':.3}
    d.key(3,hold=1700); d.run(300); c=d.calls(); assert .6<=c[-1][1]['volume_level']<=.7,c; d.run(9000)
    # the light's page
    d.key(0,hold=900); assert not d.calls(); d.save('light')
    d.key(2); assert d.calls()==[('light.turn_on',{'brightness_pct':50},[L_])]; d.key(2); d.run(200); assert d.calls()==[('light.turn_on',{'brightness_pct':60},[L_])]
    d.key(0,hold=3500); d.run(300); c=d.calls(); assert c[-1]==('light.turn_on',{'brightness_pct':1},[L_]),c             # never off
    d.key(2); d.run(200); assert d.calls()[-1][1]=={'brightness_pct':10}
    d.key(1); assert d.calls()==[('homeassistant.toggle',None,[L_])]
    if d.n<15:
        got=[]
        for _ in range(9): d.key(3); d.run(200); got+=[c[1]['hs_color'][0] for c in d.calls()]
        assert got==[0,30,60,120,180,240,280,320,0],got
        got=[]
        for _ in range(4): d.key(4); d.run(200); got+=[c[1]['color_temp_kelvin'] for c in d.calls()]
        assert got==[2700,4000,6000,2700],got
    else:
        d.key(3); assert d.calls()==[('light.turn_on',{'hs_color':[0,100]},[L_])]; d.key(9); assert d.calls()==[('light.turn_on',{'color_temp_kelvin':2700},[L_])]
    d.key(d.n-2); c=d.calls(); d.key(d.n-1); d.save('back'); d.key(6 if d.n>6 else 0); assert d.calls()[0][0]=='homeassistant.toggle'
    # the thermostat: a press never switches it, it opens its page
    d.run(9000); d.key(1); assert not d.calls(); d.save('climate')
    for _ in range(3): d.key(2)
    assert not d.calls(); d.run(900); assert d.calls()==[('climate.set_temperature',{'temperature':73},[T])]; d.key(1); assert not d.calls(); d.key(d.n-1)
    # a light that only dims
    d.key(4,hold=900); d.save('plain'); d.key(d.n-2 if d.n==6 else 5); c=d.calls(); assert c and c[0][1]=={'brightness_pct':100 if d.n==6 else 100},c; d.key(d.n-1)
    # refused commands and lost connections
    d.key(0); d.sent.clear(); d.text({'id':77,'type':'result','success':False,'error':{'message':'no'}}); d.run(); d.save('refused'); d.run(4200)
    before=d.shot().tobytes(); lib.sim_drop(); d.run(3000); assert d.shot().tobytes()==before; d.run(2000); d.save('offline'); d.key(0); assert not d.calls()
    d.login(STATES); assert d.shot().tobytes()==before,hex(pid)
    print('ok:',d.status()['model']['name'])
# --- the original counts its keys from the right, the others from the left
lib.sim_model(0x60); d=Small(0x60,layout(15),STATES); d.rep([1]+[0]*4+[1]+[0]*10); d.run(); d.rep([1]+[0]*15); d.run(); assert d.calls()==[('homeassistant.toggle',None,[L_])]
# --- adjust keys work on the Stream Deck + as well
lib.sim_model(0x84); l=layout(8); l['pages'][1]['keys']=[]; d=Deck(l); Small.login(d,STATES); d.key(3); assert Small.calls(d)==[('media_player.volume_set',{'volume_level':.35},[M_])]
print('other models ok')
