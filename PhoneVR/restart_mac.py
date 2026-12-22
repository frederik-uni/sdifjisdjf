"""Run after saving and closing Skyrim. Explicit command, no shell interpolation."""
import argparse, json, subprocess
from pathlib import Path
from apply_resolution import apply, resolution

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('plan',type=Path);p.add_argument('--prefs',type=Path,required=True)
    p.add_argument('--launch',nargs=argparse.REMAINDER,required=True)
    a=p.parse_args()
    if not a.launch:p.error('Provide an explicit CrossOver launch command')
    if input('Confirm Skyrim is closed and progress saved [yes]: ')!='yes':return
    w,h=resolution(json.loads(a.plan.read_text()));apply(a.prefs,w,h,borderless=0)
    subprocess.Popen(a.launch,start_new_session=True)
if __name__=='__main__':main()
