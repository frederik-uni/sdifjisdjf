from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function clamp01('):s.index('function perceive(')]
code += '''
const assert=require('node:assert/strict');
const p={gain:1,contrast:1,motion:0,threshold:.06,static:1,trail:0,peripheral:0,color:'normal'};
const input=new Uint8ClampedArray([100,120,140,255,0,0,0,255]);
let r=transformPixels(input,null,null,2,1,p,1);assert.deepEqual(r.out,input);
r=transformPixels(input,null,null,2,1,{...p,color:'mono'},1);assert.equal(r.out[0],r.out[1]);assert.equal(r.out[1],r.out[2]);
r=transformPixels(input,new Float32Array([.46,0]),null,2,1,{...p,motion:1,static:0},1);assert.ok(r.out[0]<10);
r=transformPixels(input,new Float32Array([0,0]),null,2,1,{...p,motion:1,static:0},1);assert.ok(r.out[0]>100);
r=transformPixels(input,null,null,2,1,{...p,color:'red'},1);assert.equal(r.out[1],0);assert.equal(r.out[2],0);
const dark=new Uint8ClampedArray([30,30,30,255]);r=transformPixels(dark,null,null,1,1,{...p,local:1},1);assert.ok(r.out[0]>30);
const bright=new Uint8ClampedArray([255,255,255,255]);r=transformPixels(bright,null,null,1,1,{...p,glare:1},1);assert.ok(r.out[0]<255);
r=transformPixels(new Uint8ClampedArray([0,0,0,255]),new Float32Array([1]),new Float32Array([0]),1,1,{...p,lightTrail:1},1);assert.ok(r.out[0]>0);
console.log('Perception pixel tests passed');
'''
subprocess.run(['node','-e',code],check=True)
