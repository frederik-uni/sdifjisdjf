from pathlib import Path
s=Path('src/NativePhone.cpp').read_text()
assert s.count('std::lock_guard lifecycle(s.lifecycle)')==2
stop=s.split('void stop(){auto& s=state();')[1].split('void capture')[0]
assert stop.index('s.worker.join()')<stop.index('std::lock_guard l(s.lock)')<stop.index('readback()=Readback{}')
capture=s.split('bool capture(void* ptr',1)[1]
assert capture.index('std::unique_lock l(s.lock,std::try_to_lock)') < capture.index('if(!l){health(HealthEvent::captureBusy);return false;}if(!s.running)return false;') < capture.index('reinterpret_cast<IDXGISwapChain*>')
worker=s.split('void run() noexcept {',1)[1].split('std::array<float,4> headPose()',1)[0]
assert worker.index('try {') < worker.index('std::thread encoder(encodeLoop)') < worker.index('}catch(...){s.running=false;}')
assert 's.rtcActive=false' in stop and 's.sentAt={};s.poseTime={};' in stop
assert 'try{if(pc)pc->close();}catch(...){}' in Path('src/VideoStream.cpp').read_text()
print('v55 lifecycle source guards passed')
