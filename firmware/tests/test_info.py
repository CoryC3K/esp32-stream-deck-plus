# The info screen: hold both upper corner keys, on every deck and in every state.
from host import *
MODELS={0x84:(4,8),0x80:(5,15),0x6C:(8,32),0x9A:(4,8),0x63:(3,6),0x60:(5,15)}
L_='light.lamp'
ATTR=dict(supported_color_modes=['color_temp','hs'],color_mode='color_temp',color_temp_kelvin=2700,min_color_temp_kelvin=2000,max_color_temp_kelvin=6500,brightness=115,friendly_name='Lamp')
class D(Deck):
    def __init__(s,pid,layout):
        assert lib.sim_model(pid); s.pid=pid; s.cols,s.n=MODELS[pid]; s.pics=0; super().__init__(layout)
    def down(s,*keys):
        k=[int(i in keys) for i in range(s.n)]
        if s.pid==0x60: k=[k[i//5*5+4-i%5] for i in range(15)]
        s.rep(([1] if s.pid in (0x63,0x60) else [1,0,s.n,0])+k+([0,0] if s.pid==0x9A else []))
    def login(s):
        s.text({'type':'auth_required'}); s.text({'type':'auth_ok'}); i=[m['id'] for m in s.sent if m['type']=='subscribe_entities'][-1]
        s.text({'id':i,'type':'event','event':{'a':{L_:{'s':'on','a':ATTR},'switch.x':{'s':'off','a':{}}}}}); s.run(300); s.sent.clear()
    def calls(s): c=[m['service'] for m in s.sent if m['type']=='call_service']; s.sent.clear(); return c
    def image(s): return {k:v for k,v in s.jp.items()}
    def combo(s,ms=2100): a,b=0,s.cols-1; s.down(a); s.run(300); s.down(a,b); s.run(ms); s.down(b); s.run(60); s.down(); s.run(100)
    def upright(s,im): return im if s.pid==0x84 else im.rotate(180) if s.pid not in (0x63,0x60) else im.transpose(Image.FLIP_TOP_BOTTOM).rotate(-90) if s.pid==0x63 else im.rotate(180)
    def save(s,name):
        px=s.keys[0].width; g=18; bar=s.pid==0x9A
        if s.pid==0x84: im=s.shot()
        else:
            im=Image.new('RGB',(s.cols*(px+g)+g,s.n//s.cols*(px+g)+g+(76 if bar else 0)),(38,38,38))
            for i in range(s.n): im.paste(s.upright(s.keys[i]),(g+i%s.cols*(px+g),g+i//s.cols*(px+g)))
            if bar: im.paste(s.strip.crop((0,0,248,58)).rotate(180),(im.width//2-124,im.height-76))
        im.save(HERE+'/out/info-%s-%02x.png'%(name,s.pid))
for pid,(cols,n) in MODELS.items():
    sw=dict(type='entity',entity='switch.x',icon='fan'); lamp=dict(type='entity',entity=L_,icon='lamp')
    page=dict(type='page',page='two',label='More')
    def layout(a,b,**k): keys=[None]*n; keys[0]=a; keys[cols-1]=b; keys[cols]=sw; return dict(pages=[{'id':'one','name':'One','keys':keys},{'id':'two','name':'Two','keys':[]}],**k)
    # nothing in the corners is ever triggered, whatever is there and in whatever order
    off=dict(type='action',action='light.turn_off',data={'entity_id':'all'},hold=True,label='Off')
    adj=dict(type='adjust',entity=L_,step=10,label='Up')
    for a,b in ((sw,sw),(lamp,lamp),(off,page),(adj,adj),(page,off),(None,sw)):
        d=D(pid,layout(a,b)); lib.sim_link(1,0,1,b'Home network',b''); d.login(); d.run(); before=d.image()
        d.combo(); assert not d.calls(),(hex(pid),a,b); info=d.image(); assert all(info[i]!=before[i] for i in range(n) if i in info and (i<6))
        # stays, also when things change underneath, and the next key only closes it
        d.run(5000); assert d.image()==info; d.down(cols); d.run(); d.down(); d.run(300); assert not d.calls() and d.image()==before and d.status()['page']=='one',(hex(pid),a,b)
        d.down(cols); d.run(); d.down(); d.run(); assert d.calls()==['toggle']; d.run(500)
        # let go too early: nothing happens
        d.combo(1500); d.run(3000); assert not d.calls() and d.image()==before
        # the other order
        d.down(cols-1); d.run(100); d.down(0,cols-1); d.run(2100); d.down(); d.run(); assert d.image()==info and not d.calls(); d.save('ok')
    # on their own the corner keys still work: on release, or after a while
    d=D(pid,layout(sw,lamp)); lib.sim_link(1,0,1,b'Home network',b''); d.login()
    d.down(0); d.run(100); assert not d.calls(); d.down(); d.run(); assert d.calls()==['toggle']
    d.down(0); d.run(900); assert d.calls()==['toggle']; d.down(); d.run(); assert not d.calls()
    d.down(cols-1); d.run(100); d.down(); d.run(); assert d.calls()==['toggle']
    d=D(pid,layout(adj,sw)); d.login(); d.down(0); d.run(1700); d.down(); d.run(300); assert len(d.calls())>=3
    # before Home Assistant ever answered, without Wi-Fi, in the hotspot, and after a lost connection
    long=b'An-Extremely Long-Network-Name32'
    for name,link in (('needs-ha',(1,0,0,b'Home network',b'')),('no-ha',(1,0,1,long,b'')),('no-wifi',(0,0,1,long,b"Can't find the Wi-Fi network")),('hotspot',(0,1,1,b'Home network',b'')),('new',(0,1,0,b'',b''))):
        d=D(pid,layout(sw,sw)); lib.sim_link(*link); d.run(9500); d.combo(); d.save(name); a=d.image(); d.down(cols); d.run(); d.down(); d.run(2000); assert d.image()[0]!=a[0] and not d.calls(),name
    lib.sim_link(1,0,1,b'Home network',b''); d.login(); d.run(); before=d.image(); lib.sim_drop(); d.run(6000); d.combo(); d.save('lost')
    d.login(); d.run(3000); d.down(cols); d.run(); d.down(); d.run(500); assert d.image()==before      # came back meanwhile
    # a dark deck: it lights up and shows it
    d=D(pid,layout(sw,sw,idle_minutes=1,idle_brightness=0)); lib.sim_link(1,0,1,b'Home network',b''); d.login(); before=d.image(); d.run(61000); assert d.bright[-1]==0; d.combo(); assert d.bright[-1]!=0 and d.image()!=before and not d.calls()
    # a dial or the strip closes it too
    if pid==0x84:
        d.turn(0,1); d.run(300); assert d.image()==before; d.combo(); d.touch(1,300); d.run(300); assert d.image()==before and not d.calls()
        # hidden light shows keep their keys, also if they are in the corners
        for hold,col in ((8,5),(1,4)):
            keys=[sw]*8; d=D(pid,dict(pages=[{'id':'one','name':'One','keys':keys}],shows=dict(hold=hold,colors=col,storm=6,lights=[L_],groups=[]))); d.login(); before=d.image()
            d.down(hold-1); d.run(100); d.down(hold-1,col-1); d.run(2500); assert d.image()==before and 'turn_on' in d.calls(); d.down(); d.run(); d.down(1); d.run(100); d.down(); d.run(3000); d.calls()
        d=D(pid,dict(pages=[{'id':'one','name':'One','keys':[sw]*8}],shows=dict(hold=1,colors=5,storm=6,lights=[L_],groups=[]))); d.login(); before=d.image(); d.combo(); assert not d.calls() and d.image()!=before
    print('info ok:',hex(pid))
