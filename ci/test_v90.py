from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function updateHeat'):s.index('function lightSourceSignal')]
subprocess.run(['node','-e',f+'''const a=require('assert'),h=new Map();let x={id:1,tracked:true,speed:350,stamina:1};updateHeat(h,[x],100);a.equal(x.simulatedHeat,1);x.speed=0;updateHeat(h,[x],250);a(x.simulatedHeat>.9&&x.simulatedHeat<1);updateHeat(h,[x],2000);a.equal(x.simulatedHeat,.25);updateHeat(h,[],2150);a.equal(h.size,0);a.equal(thermalPersistenceSignal({})[0],0);updateHeat(h,Array.from({length:100},(_,i)=>({id:i+1})),2300);a.equal(h.size,64);'''],check=True)
assert "updateHeat(heatHistory,worldActors,worldAt)" in s
print('v90 thermal persistence tests passed')

f=s[s.index('function conditionLabel'):s.index("setInterval(async()=>{if(!active||el('worldMode')")]
subprocess.run(['node','-e',f+"""const a=require('assert');
a.equal(conditionLabel('weather',{weather:'rain-snow'}),'Weather: Rain and snow');
a.equal(conditionLabel('weather',{weather:null}),'');
a.equal(conditionLabel('weather',{weather:'unrecognized'}),'');
a.equal(conditionLabel('gameTime',{gameHour:0}),'00:00 · Night (game time)');
a.equal(conditionLabel('gameTime',{gameHour:5.25}),'05:15 · Dawn (game time)');
a.equal(conditionLabel('gameTime',{gameHour:7}),'07:00 · Day (game time)');
a.equal(conditionLabel('gameTime',{gameHour:18}),'18:00 · Dusk (game time)');
a.equal(conditionLabel('gameTime',{gameHour:20}),'20:00 · Night (game time)');
for(const bad of [null,NaN,Infinity,-1,24,'12'])a.equal(conditionLabel('gameTime',{gameHour:bad}),'');
"""],check=True)
assert 'drawConditions(c,a,conditionLabel(mode,worldConditions),strength)' in s
print('v90 weather and game-clock cue tests passed')
