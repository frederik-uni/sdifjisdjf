from pathlib import Path
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
helper=s.split('void invalidateRtcSession(){',1)[1].split('void encodeLoop()',1)[0]
for token in ['phonevideo::stop()', 's.rtcActive=false','s.expires={}','s.frameHistory.clear()', 's.pair.clear()', '++s.generation']:
    assert token in helper, token
assert 'invalidateRtcSession();lastGeneration=0;sent=0;' in s
assert 'RTC session inactive' in s
assert 'r.status===409&&pc===peer' in s
v=(root/'src/VideoStream.cpp').read_text()
assert 's->recovery.success();if(result==EncodeResult::skipped)' in v
print('v118 recovery integration source checks passed')
