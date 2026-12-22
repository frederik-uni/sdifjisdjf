from pathlib import Path
s=Path('src/NativePhone.cpp').read_text()
assert 'Clock::now()+std::chrono::seconds(2)' in s
assert 'Clock::now()+std::chrono::seconds(3)' in s
assert 'req.size()>65536)return;' in s
assert 'if(!metadata.empty())phonevideo::sendMetadata(metadata);' in s
assert 's.token.clear();s.headsetToken.clear();' in s
worker=s.split('void run() noexcept {',1)[1].split('std::array<float,4> headPose()',1)[0]
assert worker.index('ScopeExit reset([&]() noexcept {s.running=false;})') < worker.index('WSAStartup(') < worker.index('ScopeExit winsock([]() noexcept {WSACleanup();})') < worker.index('socket(AF_INET')
print('v53 source guards passed')
