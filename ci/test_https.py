"""The https helper passes requests through unchanged, says when Skyrim is off, and keeps its key private."""
import asyncio, stat, sys, tempfile
from pathlib import Path
try:
    import ssl
except ImportError:
    print('SKIPPED: this Python has no working SSL'); raise SystemExit
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'PhoneVR'))
from start_https import certificate, private_address, start

async def talk(port, cert, data):
    tls = ssl.create_default_context(cafile=cert)
    r, w = await asyncio.open_connection('127.0.0.1', port, ssl=tls)
    w.write(data); await w.drain(); out = await asyncio.wait_for(r.read(), 5); w.close(); return out

async def main(store):
    cert, key = certificate('127.0.0.1', store)
    assert stat.S_IMODE(key.stat().st_mode) == 0o600
    before = cert.read_bytes(); certificate('127.0.0.1', store); assert cert.read_bytes() == before
    async def echo(r, w):
        w.write(b'got ' + await r.readuntil(b'\r\n\r\n')); w.write(bytes(range(256)) * 4000); await w.drain(); w.close()
    mod = await asyncio.start_server(echo, '127.0.0.1', 0)
    proxy = await start('127.0.0.1', 0, cert, key, ('127.0.0.1', mod.sockets[0].getsockname()[1]))
    port = proxy.sockets[0].getsockname()[1]
    out = await talk(port, cert, b'GET /?token=x HTTP/1.1\r\n\r\n')
    assert out == b'got GET /?token=x HTTP/1.1\r\n\r\n' + bytes(range(256)) * 4000
    mod.close(); await mod.wait_closed()
    assert b'502' in await talk(port, cert, b'GET / HTTP/1.1\r\n\r\n')
    proxy.close()

for bad in ('8.8.8.8', '127.0.0.1', '0.0.0.0', '169.254.1.1', 'example.com'):
    try: private_address(bad); raise AssertionError(bad)
    except ValueError: pass
assert private_address('192.168.1.2') == '192.168.1.2'
with tempfile.TemporaryDirectory() as d:
    asyncio.run(main(Path(d)))
print('HTTPS helper checks passed')
