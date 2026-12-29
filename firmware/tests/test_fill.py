# The first lights on a new deck, with a made-up Home Assistant.
from host import *
lib.sim_starter.restype=lib.sim_fill.restype=C.c_char_p
PLUS=rd('../default_layout.json')
IDLE,BUSY,DONE=0,1,2
def light(id,name=None,state='off',room='',icon='',dim=1,group=0,used=0): return ['light.'+id,name or id,state,room,icon,dim,group,used]
# Plays one round of questions. used: None = Home Assistant too old. Returns the layout, or None.
def fill(rows,used=None,registry={},pid=0x84,as_text=False):
    assert lib.sim_model(pid); d=Deck(json.loads(lib.sim_starter(PLUS))); d.answer=False
    d.text({'type':'auth_required'}); d.text({'type':'auth_ok'}); d.run(); d.sent.clear()
    lib.sim_suggest(); q=d.sent.pop(); assert q['type']=='usage_prediction/common_control'
    d.text({'id':q['id'],'type':'result','success':True,'result':{'entities':used}} if used is not None else {'id':q['id'],'type':'result','success':False,'error':{'code':'unknown_command','message':'Unknown command.'}})
    q=d.sent.pop(); assert q['type']=='render_template' and all(u.startswith('light.') for u in q['variables']['used']); assert q['variables']['used']==[u for u in used or [] if u.startswith('light.')]
    d.text({'id':q['id'],'type':'result','success':True,'result':None})
    d.text({'id':q['id'],'type':'event','event':{'result':json.dumps(rows) if as_text else rows,'listeners':{}}})
    assert d.sent[0]=={'id':d.sent[0]['id'],'type':'unsubscribe_events','subscription':q['id']}
    if len(d.sent)>1:
        q=d.sent[1]; assert q['type']=='config/entity_registry/get_entries' and lib.sim_suggest_state()==BUSY
        d.text({'id':q['id'],'type':'result','success':True,'result':{e:registry.get(e) for e in q['entity_ids']}})
    assert lib.sim_suggest_state()==DONE; d.run(); assert not any('message on the deck' in l for l in d.logs),d.logs
    s=lib.sim_fill(PLUS).decode(); l=json.loads(s) if s else None
    if l: d.layout(l)
    return l
keys=lambda l,p=0: [k['entity'][6:] for k in l['pages'][p]['keys'] if k and k['type']=='entity']
dials=lambda l: [k and k['entity'] for k in l['pages'][0]['dials']]
# used ones first, in their order; other kinds of devices are never asked for
l=fill([light('b',used=1),light('a',used=1,dim=0),light('c',room='K')],['lock.front','light.b','switch.washer','light.a']); assert keys(l)==['b','a','c']; assert dials(l)==['light.b','light.c',None,'deck.brightness']
assert l['pages'][0]['keys'][6]['type']=='page' and l['pages'][0]['keys'][7]['hold'] and not keys(l,1)
# nothing known: one per room, its group first, then what is on; those without a room last
R=[light('hall',room='Hall'),light('k1',room='Kitchen'),light('k2','x','on',room='Kitchen'),light('kg',room='Kitchen',group=1),light('l1',room='Living'),light('l2',room='Living',state='on'),light('stray'),light('all',group=1)]
for used in (None,[]): assert keys(fill(R,used))==['all','kg','l2','hall','k2','l1']
assert keys(fill(R,as_text=True))==['all','kg','l2','hall','k2','l1']
# never more than six, and never more than there is room for
many=[light('n%d'%i,room='r%d'%(i%9)) for i in range(200)]
for pid,n in ((0x84,6),(0x80,6),(0x6C,6),(0x9A,6),(0x63,4),(0x60,6)): l=fill(many,pid=pid); assert len(keys(l))==n and not keys(l,1),pid
# status lights, offline ones and other nonsense stay out
E={'light.led':{'entity_category':'config'},'light.ok':{'entity_category':None}}
assert keys(fill([light('led'),light('ok'),light('gone',state='unavailable'),['switch.x','x','on','','',0,0,1],[],None,7],registry=E))==['ok']
assert fill([]) is None and fill([light('led')],registry=E) is None
# names and icons
l=fill([light('x','Ä"\\'+'é'*60,icon='mdi:floor-lamp'),light('y',icon='mdi:no-such-icon')]); k=l['pages'][0]['keys']; assert k[0]['icon']=='floor-lamp' and k[1]['icon']=='lightbulb' and len(k[0]['label'].encode())<=40 and k[0]['label'].startswith('Ä"\\é')
# refused, silent, or cut off
def begin():
    assert lib.sim_model(0x84); d=Deck(json.loads(PLUS)); d.answer=False; d.text({'type':'auth_required'}); d.text({'type':'auth_ok'}); d.run(); d.sent.clear(); lib.sim_suggest(); return d
d=begin(); d.text({'id':d.sent[-1]['id'],'type':'result','success':True,'result':{'entities':[]}}); d.text({'id':d.sent[-1]['id'],'type':'result','success':False,'error':{'message':'no'}}); assert lib.sim_suggest_state()==DONE and not lib.sim_fill(PLUS)
d=begin(); d.run(19000); assert lib.sim_suggest_state()==BUSY; d.run(2000); assert lib.sim_suggest_state()==DONE and not lib.sim_fill(PLUS)
d=begin(); lib.sim_drop(); assert lib.sim_suggest_state()==IDLE; lib.sim_suggest(); assert lib.sim_suggest_state()==IDLE
print('first lights ok')
