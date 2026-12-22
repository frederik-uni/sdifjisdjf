"""Start a LAN-only Caddy HTTPS proxy with a locally trusted CA."""
import argparse
import ipaddress
import shutil
import subprocess
import tempfile
from pathlib import Path

def config(address):
    ip = ipaddress.IPv4Address(address)
    if not ip.is_private or ip.is_loopback or ip.is_unspecified or ip.is_link_local:
        raise ValueError('Use the Mac private LAN IPv4 address')
    return f'https://{ip}:8443 {{\n    bind {ip}\n    tls internal\n    reverse_proxy 127.0.0.1:8766\n    header Referrer-Policy no-referrer\n}}\n'

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('address'); args=p.parse_args()
    text=config(args.address)
    caddy=shutil.which('caddy')
    if not caddy: p.error('Install Caddy first (brew install caddy)')
    print(f'Phone URL: https://{args.address}:8443/ (append your existing token fragment)',flush=True)
    print('Trust the Caddy local root CA on your phone before enabling tracking.',flush=True)
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'Caddyfile';path.write_text(text)
        subprocess.run([caddy,'run','--config',str(path),'--adapter','caddyfile'],check=True)
if __name__=='__main__': main()
