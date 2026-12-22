from pathlib import Path
s=(Path(__file__).resolve().parents[1]/"src/NativePhone.cpp").read_text()
assert 'if(expired){if(!wasExpired){phonevideo::stop()' in s
assert 'wasExpired=false' in s
assert 'if(readback().device)readback()=Readback{}' in s
assert 'if(depthReadback().device)depthReadback()=DepthReadback{}' in s
assert 's.pair.empty()||!s.black||Clock::now()-s.pairAt>std::chrono::milliseconds(500)' in s
print('v110 source integration checks passed')
