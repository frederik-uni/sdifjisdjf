from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
parts=[s[s.index('const even='):s.index("el('fit').onclick")],s[s.index('function centeredRegions'):s.index('function remoteCenter')]]
subprocess.run(['node','-e', 'const assert=require("assert");'+''.join(parts)+'''assert.deepStrictEqual(autoLayout(1700,850,1).dims,[850,850]);assert.deepStrictEqual(autoLayout(1701,851,1).positions,[0,0,850,0]);assert.deepStrictEqual(autoLayout(3000,2400,.5).dims,[750,1200]);assert.throws(()=>autoLayout(850,1700,1));assert.throws(()=>autoLayout(1700,850,NaN));assert.throws(()=>autoLayout(100,50,1));assert(resolutionReceipt({actualWidth:850,actualHeight:850},850,850).startsWith('Observed dimensions match'));assert(resolutionReceipt({actualWidth:850,actualHeight:850},900,850).startsWith('Observed dimensions differ'));assert(resolutionReceipt({},850,850).startsWith('Render dimensions not observed'));'''],check=True)
assert "await setRemoteMode(0);if(encodeShared(snapshot())!==lastShared)" in s
print('v76 layout and resolution receipt checks passed')
