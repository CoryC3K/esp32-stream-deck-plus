# Holiday themes: dates, visitors that never get in the way, and the egg hunt.
from host import *
from datetime import date,timedelta
DAY=lambda n: date(1970,1,1)+timedelta(n)
for y,m,d in ((2024,3,31),(2025,4,20),(2026,4,5),(2027,3,28),(2028,4,16),(2029,4,1),(2030,4,21),(2038,4,25),(2285,3,22)): assert DAY(lib.sim_easter(y))==date(y,m,d),y
on=[x for n in range(366) for x in [date(2027,1,1)+timedelta(n)] if lib.sim_theme_on(x.year,x.month,x.day)]
assert on[0]==date(2027,3,14) and on[-1]==date(2027,3,29) and len(on)==16,on
print('dates ok')
T='light.lamp'; A=dict(supported_color_modes=['color_temp','hs'],brightness=150,color_mode='hs',hs_color=[30,50])
def make(theme,pid=0x84,n=8,dials=True,**k):
    assert lib.sim_model(pid)
    l=dict(pages=[dict(id='a',name='A',keys=[dict(type='entity',entity='switch.k%d'%i,icon='fan') for i in range(n)],dials=[dict(entity=T)]*4 if dials else [])],**k)
    if theme: l['theme']=theme
    d=Deck(l); d.n=n; d.pid=pid; d.pics=[]
    d.text({'type':'auth_required'}); d.text({'type':'auth_ok'})
    i=[m['id'] for m in d.sent if m['type']=='subscribe_entities'][-1]
    d.text({'id':i,'type':'event','event':{'a':dict({'switch.k%d'%j:{'s':'off','a':{}} for j in range(n)},**{T:{'s':'on','a':A}})}})
    d.date=[m for m in d.sent if m['type']=='render_template']; d.run(200); return d
def press(d,*k): d.rep(([1] if d.pid==0x63 else [1,0,d.n,0])+[int(i in k) for i in range(d.n)])
def calls(d): c=[(m['domain']+'.'+m['service'],m['target']['entity_id'][0]) for m in d.sent if m['type']=='call_service']; d.sent.clear(); return c
def moves(d,ms):      # how long something differed from `still`, on the strip and on the keys
    a=b=0
    for _ in range(ms//20):
        d.run(20); a+=d.strip.tobytes()!=d.still[0]; b+=any(d.keys[i].tobytes()!=d.still[1][i] for i in range(d.n))
    return a*20,b*20
def still(d): d.still=(d.strip.tobytes(),{i:d.keys[i].tobytes() for i in range(d.n)})
for bad in ('xmas','Easter'): assert 'theme' in lib.sim_layout(json.dumps(dict(theme=bad,pages=[dict(id='a')])).encode()).decode()
# without a theme nothing moves and nothing extra is asked for
d=make(None); still(d); assert not d.date and moves(d,60000)==(0,0)
# Easter: bunny, then eggs, and then they become rare. Everything is as before afterwards.
plain=d.still
d=make('easter'); d.run(30000); still(d); ref=d.still; assert all(ref[1][i]!=plain[1][i] for i in range(8)) and ref[0]!=plain[0]
d=make('easter'); d.still=ref; assert not d.date
a,b=moves(d,30000); assert 6000<a<11000 and 4000<b<12000,(a,b); assert moves(d,330000)==(0,0)
a,b=moves(d,18*60000+20000); assert a>5000; assert not calls(d)
# by date: nothing until Home Assistant says it is time, also at midnight, and it ends again
d=make('auto'); d.still=plain; assert len(d.date)==1; say=lambda s: d.text({'id':d.date[0]['id'],'type':'event','event':{'result':s,'listeners':{}}})
for s in ('day 2027-03-13','day 2027-13-40','nonsense',None,7): say(s); assert moves(d,12000)==(0,0),s
say('day 2027-03-14'); d.run(300); d.still=ref; a,b=moves(d,30000); assert a and b; say('day 2027-03-30'); d.run(300); d.still=plain; assert moves(d,20*60000)==(0,0)
d=make('auto'); d.text({'id':d.date[0]['id'],'type':'result','success':False,'error':{'message':'no'}}); d.still=plain; assert moves(d,3000)==(0,0)     # no message on the deck
# a touch: the key or dial does what it always does, at once, and the visitor is gone
for what in ('bunny','eggs'):
    d=make('easter'); d.still=ref
    while not moves(d,20)[what=='eggs']: pass
    d.run(2500); t=d.now; press(d,1); assert calls(d)==[('homeassistant.toggle','switch.k1')]; d.run(40); press(d); d.run(60); assert moves(d,3900)==(0,0),what
    d=make('easter'); d.still=ref
    while not moves(d,20)[what=='eggs']: pass
    d.run(2500); d.turn(0,1); d.run(20); assert calls(d)==[('light.turn_on',T)]; d.run(300); assert all(d.keys[i].tobytes()==ref[1][i] for i in range(8))
# what it sends stays within what USB can carry, so that nothing queues up
d=make('easter'); got=[]; d.run(20)
for _ in range(1400):
    old=dict(d.jp); d.run(20); got.append(sum(len(v) for k,v in d.jp.items() if old.get(k) is not v))
for w in (50,100): top=max(sum(got[i:i+w]) for i in range(len(got)-w)); assert top<w*20*55,(w,top)
# not while the screen is off or Home Assistant is gone
d=make('easter',idle_minutes=1,idle_brightness=0); d.run(70000); assert d.bright[-1]==0; still(d); assert moves(d,20*60000)==(0,0)
print('visitors ok')
# --- the egg hunt
S=dict(hold=8,eggs=4,lights=[T])
def combo(d,a=7,b=3): press(d,a); d.run(100); press(d,a,b); d.run(40); press(d); d.run(20)
def eggs(d,grass): return [i for i in range(d.n) if d.keys[i].tobytes()!=grass]
def hunt(d,miss=0,grasswait=1000):
    d.run(grasswait); grass=d.keys[0].tobytes(); assert len({d.keys[i].tobytes() for i in range(d.n)})==1
    n=0; end=d.now+45000; asked=d.now
    while d.now<end and not any('eggs' in s for s in d.logs):
        d.run(20); e=eggs(d,grass)
        if len(e)==1 and d.now-asked>700:
            n+=1; asked=d.now
            if n>miss: press(d,e[0]); d.run(40); press(d)
            else:
                while eggs(d,grass) and not d.logs: d.run(20)
    assert d.now<end; return d.logs[-1]
d=make(None,shows=S); combo(d); r=hunt(d); assert '12 of 12' in r,r; c=calls(d); assert set(c)=={('light.turn_on',T)} and len(c)==1,c      # lamps only at the end
press(d,1); d.run(40); press(d); d.run(1000); calls(d); d.run(2000)                      # a late press for an egg does nothing
d.still=plain; d.run(9000); assert len(calls(d))>=3; d.run(25000); assert moves(d,2000)==(0,0); calls(d); press(d,1); assert calls(d)==[('homeassistant.toggle','switch.k1')]
d=make(None,shows=S); combo(d); r=hunt(d); calls(d); press(d,1); d.run(40); press(d); d.run(20); assert ('homeassistant.toggle','switch.k1') not in calls(d); d.run(3000); assert len(calls(d))>=1   # the lamps went on
d=make(None,shows=S); combo(d); assert '4 of 12' in hunt(d,8); d=make(None,shows=S); combo(d); r=hunt(d,99); assert 'kept' in r; d.run(20000); assert not calls(d)
d=make(None,shows=S); combo(d); d.run(4000); d.turn(0,1); d.run(300); assert not calls(d); d.still=plain; assert moves(d,500)==(0,0)     # a dial ends it
d=make(None,shows=dict(S,lights=[])); combo(d); assert '12 of 12' in hunt(d); d.run(5000); assert not calls(d)
d=make(None,shows=S); combo(d); lib.sim_drop(); hunt(d); d.run(2000); assert not calls(d)          # works without Home Assistant too
# tapping the bunny starts one, tapping elsewhere still switches the light
def white(d): a=d.strip.load(); b=Image.frombytes('RGB',(800,100),ref[0]).load(); xs=[x for x in range(800) for y in (40,60,70) if sum(abs(p-q) for p,q in zip(a[x,y],b[x,y]))>120]; return sum(xs)//len(xs) if xs else None
for near in (True,False):
    d=make('easter',shows=S); d.run(2600); x=white(d); assert x; d.touch(1,x if near else (x+400)%800); d.run(1000)
    assert calls(d)==([] if near else [('light.turn_off',T)]); assert (d.keys[0].tobytes()==ref[1][0])!=near
print('egg hunt ok')
# other decks: eggs fall where pictures are small enough, and the hunt works on all
for pid,n in ((0x6C,32),(0x9A,8),(0x80,15),(0x63,6)):
    l=dict(hold=n,eggs=4,lights=[T]); d=make('easter',pid,n,False,shows=l); still(d)
    a,b=moves(d,30000); assert bool(b)==(pid!=0x63),(hex(pid),b); calls(d)
    d=make(None,pid,n,False,shows=l); still(d); combo(d,n-1); assert '12 of 12' in hunt(d); d.run(40000); assert moves(d,1000)[1]==0,hex(pid)
print('other decks ok')
# the colors of a light's own page stay what they are, and a missing device still stands out
lib.sim_model(0x84); K=dict(type='entity',entity=T,icon='lamp')
def page(theme):
    l=dict(pages=[dict(id='a',name='A',keys=[K,dict(type='entity',entity='switch.gone',icon='fan')],dials=[dict(entity=T)])],**({'theme':theme} if theme else {}))
    d=Deck(l); d.n=8; d.pid=0x84; d.text({'type':'auth_required'}); d.text({'type':'auth_ok'}); i=[m['id'] for m in d.sent if m['type']=='subscribe_entities'][-1]
    d.text({'id':i,'type':'event','event':{'a':{T:{'s':'on','a':A}}}}); d.run(200); gone=d.keys[1].copy(); d.key(0,hold=900); d.run(300); return d,gone
a,g=page(None); b,h=page('easter'); assert all(a.keys[i].tobytes()==b.keys[i].tobytes() for i in range(6)) and a.keys[7].tobytes()!=b.keys[7].tobytes()
assert any(r>150 and g_<90 and b_<90 for r,g_,b_ in h.resize((60,60)).get_flattened_data()); b.shot().save(HERE+'/out/easter-color.png')
print('colors ok')
