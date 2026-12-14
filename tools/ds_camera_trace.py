#!/usr/bin/env python3
"""Per-frame DS camera trace from a DS_WATCH=021695E0:48 log (look/eye/target/offset).

Record with: DS_WATCH=021695E0:48 dsperate-headless ROM --direct --load-state S
  --script SCRIPT --frames N 2>&1 | grep "watch.*write32" > trace.log
Then: ds_camera_trace.py trace.log START STOP STEP
"""
import re,math,sys
def load(path):
    fr={}
    for l in open(path):
        m=re.match(r"\[watch\] cpu9 write32 ([0-9a-f]+) = ([0-9a-f]+) pc \w+ t \d+ frame (\d+)",l)
        if not m: continue
        a=int(m[1],16)-0x021695E0; v=int(m[2],16); v=v-(1<<32) if v>=1<<31 else v
        fr.setdefault(int(m[3]),{})[a]=v
    out=[];cur={}
    for f in sorted(fr):
        cur.update(fr[f]); out.append((f,dict(cur)))
    return out
def vec(c,o): return tuple(c.get(o+4*i,0)/4096 for i in range(3))
if __name__=="__main__":
    for f,c in load(sys.argv[1])[int(sys.argv[2]):int(sys.argv[3]):int(sys.argv[4])]:
        t=vec(c,0x18);o=vec(c,0x24);lk=vec(c,0);e=vec(c,0x0c)
        d=(e[0]-lk[0],e[1]-lk[1],e[2]-lk[2]); h=math.hypot(d[0],d[2])
        print(f,"tgt(%.0f,%.0f,%.0f) off(%.1f,%.1f,%.1f) | eye-look h=%.1f dy=%.1f yaw=%.1f | look-tgt dy=%.1f"%(*t,*o,h,d[1],math.degrees(math.atan2(-d[0],-d[2]))%360,lk[1]-t[1]))
