"""Every setting and button has a place on the controller page, and the next step is always right."""
import json
import re
import subprocess
from pathlib import Path

source = (Path(__file__).resolve().parents[1] / 'src/NativePhone.cpp').read_text()
page = ''.join(re.findall(r'R"HTML\((.*?)\)HTML"', source[source.index('pageParts[]={'):], re.S))
tables = page[page.index('const layoutPages='):page.index('const animalTiles=')]
step = page[page.index('function nextStep('):page.index('function make(tag')]
script = tables + step + '''
const keys=layoutPages.flatMap(p=>p[3]).flatMap(g=>g[2]).map(i=>i[0]);
const s=(w,h)=>({actualWidth:w,actualHeight:h}),h=o=>({online:true,armed:true,mode:0,playing:false,pfps:300,latencyMs:60,...o}),want=[850,850];
const steps=[[null,null],[s(850,850),h(),false],[s(850,850),null,true],[s(850,850),h({armed:false}),true],[s(0,0),h(),true],[s(1470,956),h(),true],[s(1470,956),h(),true,true],
 [s(850,850),h(),true],[s(850,850),h({mode:1}),true],[s(850,850),h({mode:1,playing:true}),true],[s(850,620),h(),true],[s(850,620),h(),true,true],[s(850,621),h(),true]].map(([a,b,held,saved])=>nextStep(a,b,want,held,saved));
console.log(JSON.stringify({keys,items:layoutPages.flatMap(p=>p[3]).flatMap(g=>g[2]),steps}));'''
out = json.loads(subprocess.run(['node', '-e', script], check=True, capture_output=True, text=True).stdout)

placed = [part for key in out['keys'] for part in key.lstrip('=').split('|')]
assert len(placed) == len(set(placed)), 'a control is listed twice'
settings = re.search(r'const settingsIds=\[(.*?)\]', page, re.S)[1]
wanted = set(re.findall(r'''["'](\w+)["']''', settings)) | set(re.findall(r'id="?(\w+)"?[^>]*type="(?:number|checkbox)"', page))
missing = {name for name in wanted if name not in placed}
assert not missing, missing
controller = page[page.index("if(role==='controller'){"):page.index('const layoutPages=')]
buttons = {b for b in re.findall(r"remoteButton\('([^']+)'[,)]", controller)}
phone_only = {'Enable headset', 'Enable tracking', 'Recenter', 'Calibrate tracking axes', 'Reset tracking axes', 'Start or stop position tracking (WebXR)'}
elsewhere = {'Start headset', 'Stop headset', 'Measure '}  # the main button; the two lens buttons share one line of code
assert not {b for b in buttons - phone_only - elsewhere if b not in placed}
assert {'Measure left lens from photo', 'Measure right lens from photo'} <= set(placed)
for item in out['items']:
    assert item[0].startswith('=') or item[1].strip(), item

assert [s.get('go') for s in out['steps']] == [None, 'control', 'link', None, None, 'size', None, 'start', 'stop', 'stop', 'crop', 'crop', None]
assert [s['at'] for s in out['steps']] == [0, 0, 0, 1, 2, 2, 2, 3, 3, 4, 2, 2, 2]
crop = page[page.index('function cropRegions('):page.index('function make(tag')]
subprocess.run(['node', '-e', crop + '''require('node:assert/strict').deepEqual(cropRegions([[100,50,1286,1318],[1600,60,900,800]],1286,936),[[100,241,1286,936],[1600,60,900,800]]);'''], check=True)
# Renaming list entries must not change the values that are saved.
assert 'const v=o.value;o.value=v;o.textContent=' in page
print('Layout and next step checks passed')
