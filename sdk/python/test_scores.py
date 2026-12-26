import json, random, subprocess, os
from loop0 import scores as s
H=[44,46,43,47,45,42,48,45,44,46,47,43,45,46]; R=[55,56,54,55,57,55,54,56,55,55,54,56,55,56]
a,p=s.ready(48,H,54,R,432,465)
assert abs(sum(p.values())-a)<=.5
assert s.ready(48,H[:6],54,R,432,465) is None
assert s.ready(30,H,62,R,250,465)[0]<a<s.ready(60,H,50,R,480,465)[0]
assert s.zones([80,100,120,140,160,190],190)==[1,1,1,1,1] and s.effort([0]*5)==0 and s.effort([600]*5)<=100
assert s.sleep(255,480,255)==63      # exactly 62.5: halves go up in all three kits
print('sample day: ready',a,{k:round(v,1) for k,v in p.items()},'effort',s.effort([46,18,6,0,0]),'sleep',s.sleep(432,465,461))
random.seed(1); cases=[]
for _ in range(300):
    h=[random.uniform(15,120) for _ in range(14)]; r=[random.uniform(40,80) for _ in range(14)]; b=[random.randint(45,195) for _ in range(200)]
    cases.append(dict(h=h,r=r,hv=random.uniform(10,140),rs=random.uniform(38,90),a=random.uniform(100,600),n=random.uniform(400,540),b=b))
js="import {ready,zones,effort,sleep} from './scores.js'; let t='';for await(const c of process.stdin)t+=c; console.log(JSON.stringify(JSON.parse(t).map(c=>[ready(c.hv,c.h,c.rs,c.r,c.a,c.n).score,effort(zones(c.b,190)),sleep(c.a,c.n,c.a*1.1)])))"
o=json.loads(subprocess.run(['node','--input-type=module','-e',js],input=json.dumps(cases),capture_output=True,text=True,cwd=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../js')).stdout)
bad=0
for c,q in zip(cases,o):
    m=[s.ready(c['hv'],c['h'],c['rs'],c['r'],c['a'],c['n'])[0],s.effort(s.zones(c['b'],190)),s.sleep(c['a'],c['n'],c['a']*1.1)]
    bad+=m!=q
half=[(a,480,b) for a in range(3,480,6) for b in range(a,a+60)]
o=json.loads(subprocess.run(['node','--input-type=module','-e',"import {sleep} from './scores.js'; let t='';for await(const c of process.stdin)t+=c; console.log(JSON.stringify(JSON.parse(t).map(c=>sleep(...c))))"],input=json.dumps(half),capture_output=True,text=True,cwd=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../js')).stdout)
assert [s.sleep(*c) for c in half]==o and sum(abs((80*a/n+20*a/b)%1-.5)<1e-9 for a,n,b in half)>20
assert not bad,bad; print('scores: Python and JavaScript give the same numbers on',len(cases),'random days and',len(half),'nights near a half')
