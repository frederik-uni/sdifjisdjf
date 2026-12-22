from pathlib import Path
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
worker=s.split('void run() noexcept {',1)[1].split('std::array<float,4> headPose()',1)[0]
assert worker.index('std::thread encoder(encodeLoop)') < worker.index('phonevr::ScopeExit join') < worker.index('while(s.running)')
assert 's.running=false;encoder.join();try{phonevideo::stop();}' in worker
for route in ('start','stop','bitrate','rtc-offer','rtc-answer'):
    part=s.split('if(path=="/'+route+'")',1)[1]
    assert 'std::lock_guard gate(videoGate)' in part[:80]
assert "navigator.wakeLock.request('screen')" in s
assert 'setInterval(syncShared,350)' in s and 'setInterval(pollRemote,500)' in s
print('v26 worker and wake-lock source checks passed (not runtime tests)')
