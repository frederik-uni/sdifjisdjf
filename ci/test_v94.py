import sys
from pathlib import Path
sys.path.insert(0,str(Path('PhoneVR').resolve()))
from discover_mac import registration, reachable
import socket
cmd=registration('PhoneVR Skyrim',8766)
assert cmd[:2]==['dns-sd','-R'] and cmd[3]=='_phonevr._tcp' and cmd[5]=='8766'
assert 'auth=token' in cmd and not any('token=' in x for x in cmd)
for name,port in [('',8766),('a'*64,8766),('bad\nname',8766),('ok',0),('ok',65536)]:
    try: registration(name,port)
    except ValueError: pass
    else: raise AssertionError((name,port))
with socket.socket() as s:
    s.bind(('127.0.0.1',0)); s.listen(1); port=s.getsockname()[1]
    assert reachable(port)
assert not reachable(port)
print('v94 discovery registration and reachability passed')
