#!/usr/bin/python3
"""Serve PhoneVR over https on the local network, so the phone browser allows its motion sensors.

Run it next to Skyrim. It makes its own certificate, so the phone shows a warning once.
"""
import argparse, asyncio, ipaddress, os, socket, subprocess
from pathlib import Path
try:
    import ssl
except ImportError:
    raise SystemExit('This Python has no working SSL. Run it with /usr/bin/python3 instead.')

STORE = Path.home() / 'Library/Application Support/PhoneVR'

def private_address(address):
    ip = ipaddress.IPv4Address(address)
    if not ip.is_private or ip.is_loopback or ip.is_unspecified or ip.is_link_local:
        raise ValueError('Use the private Wi-Fi address of this Mac')
    return str(ip)

def lan_address():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.connect(('192.0.2.1', 9))  # Chooses a route; sends nothing.
        return s.getsockname()[0]

def certificate(address, store):
    """One certificate per address, kept so the phone has to accept it only once."""
    store.mkdir(parents=True, exist_ok=True)
    cert, key = store / f'{address}.pem', store / f'{address}.key'
    if not (cert.exists() and key.exists()):
        old = os.umask(0o077)
        try:
            subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-days', '800',
                            '-subj', '/CN=PhoneVR', '-addext', f'subjectAltName=IP:{address}', '-keyout', str(key), '-out', str(cert)],
                           check=True, capture_output=True)
        finally:
            os.umask(old)
    return cert, key

async def copy(reader, writer):
    try:
        while data := await reader.read(65536):
            writer.write(data); await writer.drain()
    except (OSError, ssl.SSLError):
        pass
    finally:
        writer.close()

def bridge(host, port):
    async def client(reader, writer):
        try:
            up_reader, up_writer = await asyncio.open_connection(host, port)
        except OSError:
            body = b'Skyrim is not running, or no save has been loaded yet.'
            writer.write(b'HTTP/1.1 502 Bad Gateway\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: %d\r\n\r\n' % len(body) + body)
            writer.close()
            return
        for w in (writer, up_writer):
            w.get_extra_info('socket').setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        await asyncio.gather(copy(reader, up_writer), copy(up_reader, writer))
    return client

async def start(address, port, cert, key, upstream=('127.0.0.1', 8766)):
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); tls.load_cert_chain(cert, key)
    return await asyncio.start_server(bridge(*upstream), address, port, ssl=tls)

async def run(address, port):
    server = await start(address, port, *certificate(address, STORE))
    print(f'Use https://{address}:{port}/ in place of http://{address}:8766/ and keep the rest of the link.', flush=True)
    async with server:
        await server.serve_forever()

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('address', nargs='?', help='Wi-Fi address of this Mac; found automatically')
    p.add_argument('--port', type=int, default=8443)
    a = p.parse_args()
    try: asyncio.run(run(private_address(a.address or lan_address()), a.port))
    except KeyboardInterrupt: pass

if __name__ == '__main__':
    main()
