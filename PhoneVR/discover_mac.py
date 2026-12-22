"""Advertise a running PhoneVR HTTP endpoint using macOS Bonjour (no credentials)."""
import argparse
import re
import select
import shutil
import socket
import subprocess
import time

SERVICE = '_phonevr._tcp'

def registration(name, port):
    if not name or len(name.encode('utf-8')) > 63 or any(ord(c)<32 for c in name):
        raise ValueError('Invalid service name')
    if not 1 <= port <= 65535:
        raise ValueError('Invalid port')
    return ['dns-sd','-R',name,SERVICE,'local.',str(port),'path=/','version=1','auth=token']

def endpoints(text):
    """Addresses in `dns-sd -L` output, without duplicates from several network interfaces."""
    found = re.findall(r'can be reached at (\S+?)\.?:(\d+) ', text)
    return list(dict.fromkeys(f'http://{host}:{port}/' for host, port in found))

def phone_url(port):
    name = subprocess.run(['scutil','--get','LocalHostName'],capture_output=True,text=True,timeout=5).stdout.strip()
    return f'http://{name}.local:{port}/' if name else None

def listen(cmd, seconds):
    """dns-sd never exits by itself, so read what it prints for a while and stop it."""
    child = subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
    out = b''; end = time.monotonic()+seconds
    try:
        while (left := end-time.monotonic()) > 0:
            if select.select([child.stdout],[],[],left)[0]:
                chunk = child.stdout.read1(65536)
                if not chunk: break
                out += chunk
    finally:
        child.terminate(); child.wait(timeout=5); child.stdout.close()
    return out.decode('utf-8','replace')

def find(seconds=3):
    names = re.findall(rf'\sAdd\s.*?{re.escape(SERVICE)}\.\s+(.+)', listen(['dns-sd','-B',SERVICE,'local.'],seconds))
    return {name.strip(): endpoints(listen(['dns-sd','-L',name.strip(),SERVICE,'local.'],seconds)) for name in dict.fromkeys(names)}

def reachable(port):
    try:
        with socket.create_connection(('127.0.0.1',port),timeout=1):
            return True
    except OSError:
        return False

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--name',default='PhoneVR Skyrim'); p.add_argument('--port',type=int,default=8766)
    p.add_argument('--find',action='store_true',help='list PhoneVR services on this network and exit')
    a=p.parse_args()
    if a.find:
        if not shutil.which('dns-sd'): p.error('macOS dns-sd is required')
        found=find()
        for name,urls in found.items(): print(name+': '+(', '.join(urls) or 'no address'))
        if not found: print('No PhoneVR service found')
        return
    try: cmd=registration(a.name,a.port)
    except ValueError as e: p.error(str(e))
    if not shutil.which('dns-sd'): p.error('macOS dns-sd is required')
    child=None
    try:
        while True:
            if reachable(a.port):
                if child is None or child.poll() is not None:
                    child=subprocess.Popen(cmd)
                    url=phone_url(a.port)
                    if url: print(f'Phone address: {url} (add the pairing link\'s ?token=... part)',flush=True)
            elif child is not None:
                child.terminate(); child.wait(timeout=5); child=None
            time.sleep(3)
    except KeyboardInterrupt:
        pass
    finally:
        if child is not None and child.poll() is None:
            child.terminate()
            try: child.wait(timeout=5)
            except subprocess.TimeoutExpired: child.kill(); child.wait()

if __name__=='__main__': main()
