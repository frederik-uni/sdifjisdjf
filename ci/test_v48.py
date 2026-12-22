from pathlib import Path
s=Path('src/NativePhone.cpp').read_text(); v=Path('src/VideoStream.cpp').read_text(); a=Path('src/DeviceAccess.h').read_text()
assert 'if(result.sent)' in s and 's.sentPose=poses' in s and 's.sentGeneration!=s.generation' in s
assert 's.sentAt={}' in s and 'std::chrono::seconds(2)' in s
frame=v.split('FrameResult frameImpl(',1)[1].split('FrameResult frame(',1)[0]
assert frame.index('result==EncodeResult::skipped)return {}') < frame.index('s->track->send(out);s->forceKey=false;s->recovery.success();') < frame.index('return {true,s->rtp->timestamp')
assert 'p=="/frame-meta"' in a
print('v48 metadata integration source checks passed')
