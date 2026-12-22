"""Advertise a running PhoneVR HTTP endpoint using macOS Bonjour (no credentials)."""
import argparse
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

def reachable(port):
    try:
        with socket.create_connection(('127.0.0.1',port),timeout=1):
            return True
    except OSError:
        return False

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--name',default='PhoneVR Skyrim'); p.add_argument('--port',type=int,default=8766)
    a=p.parse_args()
    try: cmd=registration(a.name,a.port)
    except ValueError as e: p.error(str(e))
    if not shutil.which('dns-sd'): p.error('macOS dns-sd is required')
    child=None
    try:
        while True:
            if reachable(a.port):
                if child is None or child.poll() is not None:
                    child=subprocess.Popen(cmd)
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
