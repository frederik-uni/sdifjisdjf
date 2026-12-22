"""Opt-in foreground launcher. The command MUST remain alive until Skyrim exits."""
import argparse, json, secrets, subprocess
from pathlib import Path
from apply_resolution import apply, resolution

def consume(path, nonce):
    if not path.exists(): return None
    try:
        data=json.loads(path.read_text())
        if data.get('nonce')!=nonce: return None
        w,h=resolution(data)
        if w%2 or h%2: raise ValueError('Even dimensions required')
        return w,h
    finally: path.unlink(missing_ok=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--plugins',type=Path,required=True);p.add_argument('--prefs',type=Path,required=True);p.add_argument('--launch',nargs=argparse.REMAINDER,required=True);a=p.parse_args()
    if not a.launch or not a.plugins.is_dir() or not a.prefs.is_file():p.error('Existing paths and foreground command required')
    if input('Confirm Skyrim is closed and launch command waits for game exit [yes]: ')!='yes':return
    arm=a.plugins/'PhoneVR-supervisor.arm';req=a.plugins/'PhoneVR-restart.json'
    # Exclusive arm prevents two supervisors from launching the same game.
    nonce=secrets.token_hex(16)
    with arm.open('x') as f:f.write(nonce)
    try:
        req.unlink(missing_ok=True)
        restarts=0
        while True:
            code=subprocess.call(a.launch)
            if code!=0:break
            dims=consume(req,nonce)
            if dims is None:break
            if restarts>=5:
                print("Restart limit reached; launch manually",flush=True)
                break
            restarts+=1
            apply(a.prefs,*dims,borderless=0)
            print('Restarting at',*dims,flush=True)
    finally:
        arm.unlink(missing_ok=True);req.unlink(missing_ok=True)
if __name__=='__main__':main()
