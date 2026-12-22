from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function pairRate('):s.index('let wanted=false')]
subprocess.run(['node','-e',js+'''const a=require('assert');a.equal(pairRate({generation:1,sequence:10},{generation:1,sequence:40},1000),30);a.equal(pairRate({generation:1,sequence:10},{generation:2,sequence:40},1000),0);a.equal(pairRate(null,{sequence:1},0),0);a.equal(pairRate({generation:1,sequence:10},{generation:1,sequence:9},1000),0);'''],check=True)
assert 's.pairAt=Clock::now()' in s and 'latest native pair age' in s and 's.pair.empty()||Clock::now()>=s.expires' in s
print('v46 timing tests passed')
