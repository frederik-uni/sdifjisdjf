from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function compensateFlow'):s.index('const flowState=')]
subprocess.run(['node','-e',js+'''const a=require('assert');let v=Array.from({length:8},()=>({vx:.2,vy:-.1,acc:2}));v.push({vx:.8,vy:.1});let r=compensateFlow(v,1);a.equal(r[0].vx,0);a.equal(r[0].vy,0);a(Math.abs(r[8].vx-.6)<1e-9);a.equal(r[0].acc,null);a.equal(compensateFlow(v,0),v);a.equal(compensateFlow(v.slice(0,5),1)[0].vx,.2);let mixed=Array.from({length:8},(_,i)=>({vx:i,vy:i}));a.equal(compensateFlow(mixed,1),mixed);a(Math.abs(compensateFlow(v,.5)[0].vx-.1)<1e-9);'''],check=True)
assert '"flowCompensation"' in s
print('Common motion suppression tests passed')
