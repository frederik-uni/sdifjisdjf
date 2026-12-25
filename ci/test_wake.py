"""The headset page keeps the screen on with a wake lock on https and a playing video on http."""
import re, subprocess
from pathlib import Path
source = (Path(__file__).resolve().parents[1] / 'src/NativePhone.cpp').read_text()
code = source[source.index('let wakeHandle=null'):source.index("document.addEventListener('visibilitychange',maintainWake);")]
assert not re.search(r'opacity:0[;\']', code)
subprocess.run(['node', '-e', '''const a=require('node:assert/strict');
const run=async(lock,playFails)=>{const log=[];const video={paused:true,style:{},play:async()=>{if(playFails)throw Error();video.paused=false;log.push('play');},pause(){video.paused=true;log.push('pause');}};
 const canvas={getContext:()=>({fillRect(){}}),captureStream:()=>'stream'},document={hidden:false,createElement:t=>t==='video'?video:canvas,body:{append(){}}},navigator=lock?{wakeLock:{request:async()=>{if(lock==='denied')throw Error();log.push('lock');return {released:false};}}}:{},actionStatus={textContent:''},setInterval=()=>{};
 let role='headset',headsetArmed=true;''' + code + '''
 await maintainWake();await maintainWake();const text=actionStatus.textContent;headsetArmed=false;await maintainWake();return [log.join(),text!==''];};
(async()=>{a.deepEqual(await run(true),['lock',false]);a.deepEqual(await run(false),['play,pause',false]);a.deepEqual(await run('denied'),['play,pause',false]);a.deepEqual((await run(false,true))[1],true);})().catch(e=>{console.error(e);process.exit(1);});'''], check=True)
print('Screen wake checks passed')
