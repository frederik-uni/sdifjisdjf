from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function estimateFlow'):s.index('const flowState=')]
subprocess.run(['node','-e',f+'''
const assert=require('node:assert/strict');let w=64,h=48,p=new Float32Array(w*h),c=new Float32Array(w*h);let seed=3;for(let i=0;i<p.length;i++){seed=(Math.imul(seed,1664525)+1013904223)>>>0;p[i]=seed/4294967296;}for(let y=0;y<h;y++)for(let x=2;x<w;x++)c[y*w+x]=p[y*w+x-2];let v=estimateFlow(p,c,w,h,.1,[]);assert.ok(v.length>10);assert.ok(v.every(q=>Math.abs(q.vx-.3125)<1e-6&&q.vy===0));assert.equal(estimateFlow(p,p,w,h,.1,[]).length,0);assert.equal(estimateFlow(p,c,w,h,1,[]).length,0);let old=v.map(q=>({...q,x:q.x-2/w,vx:0}));assert.ok(estimateFlow(p,c,w,h,.1,old).some(q=>q.acc>3));assert.equal(estimateFlow(new Float32Array(w*h),new Float32Array(w*h),w,h,.1,[]).length,0);
'''],check=True)
print('V19 motion tests passed')
