#!/usr/bin/env python3
"""Apply a phone-derived square render resolution to an existing SkyrimPrefs.ini."""
import argparse, datetime, json, os, re, shutil, tempfile
from pathlib import Path

def candidates():
    home=Path.home()
    root=home/'Library/Application Support/CrossOver/Bottles'
    found=set(root.glob('*/drive_c/users/*/Documents/My Games/Skyrim Special Edition*/SkyrimPrefs.ini'))
    found.update((home/'Documents/My Games').glob('Skyrim Special Edition*/SkyrimPrefs.ini'))
    return sorted({p.resolve() for p in found if p.is_file()})

def resolution(plan):
    w,h=plan.get('renderWidth'),plan.get('renderHeight')
    if plan.get('schema')==2:
        if type(w) is not int or type(h) is not int or not (64<=w<=2048 and 64<=h<=2048):
            raise ValueError('Invalid native rectangular plan: expected dimensions 64–2048')
        return w,h
    if plan.get('schema')!=1 or type(w) is not int or type(h) is not int or w!=h or not 320<=w<=2048 or w%2:
        raise ValueError('Invalid native plan: expected even square size 320–2048')
    return w,h

def update(text,w,h,borderless=1):
    settings={'isize w':('iSize W',w),'isize h':('iSize H',h),'bfull screen':('bFull Screen',0),'bborderless':('bBorderless',borderless)}
    newline='\r\n' if '\r\n' in text else '\n'
    lines=text.splitlines(); out=[]; active=False; seen=set(); sections=0
    def finish():
        for k,(name,val) in settings.items():
            if k not in seen:out.append(f'{name}={val}')
    for line in lines:
        m=re.match(r'^\s*\[([^\]]+)\]',line)
        if m:
            if active:finish()
            active=m.group(1).strip().lower()=='display'
            if active:
                sections+=1
                if sections>1:raise ValueError('Duplicate [Display] sections; edit manually')
            out.append(line);continue
        key=line.partition('=')[0].strip().lower()
        if active and '=' in line and key in settings:
            if key not in seen:
                name,val=settings[key];out.append(f'{name}={val}');seen.add(key)
        else:out.append(line)
    if active:finish()
    if not sections:
        out.extend(['','[Display]']);finish()
    return newline.join(out)+newline

def encoding(raw):
    if raw.startswith((b'\xff\xfe',b'\xfe\xff')):return 'utf-16'
    if raw.startswith(b'\xef\xbb\xbf'):return 'utf-8-sig'
    try:raw.decode('utf-8');return 'utf-8'
    except UnicodeDecodeError:return 'cp1252'

def apply(path,w,h,borderless=1):
    path=path.resolve(strict=True)
    if path.name.lower()!='skyrimprefs.ini':raise ValueError('Select an existing SkyrimPrefs.ini, not another file')
    raw=path.read_bytes(); enc=encoding(raw); new=update(raw.decode(enc),w,h,borderless).encode(enc)
    if new==raw:return None
    stamp=datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    backup=path.with_name(path.name+'.phonevr-'+stamp+'.bak');shutil.copy2(path,backup)
    fd,tmp=tempfile.mkstemp(prefix='.phonevr-',dir=path.parent)
    try:
        with os.fdopen(fd,'wb') as f:f.write(new);f.flush();os.fsync(f.fileno())
        shutil.copymode(path,tmp);os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
    return backup

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('plan',nargs='?',type=Path);ap.add_argument('--prefs',type=Path);ap.add_argument('--list',action='store_true');ap.add_argument('--apply',action='store_true',help='write settings only after Skyrim is closed');a=ap.parse_args()
    try:
        if a.list:
            for p in candidates():print(p)
            return
        if not a.plan:ap.error('provide a JSON resolution plan or --list')
        w,h=resolution(json.loads(a.plan.expanduser().read_text()))
        paths=[a.prefs.expanduser()] if a.prefs else candidates()
        if len(paths)!=1:
            print('Select your active preferences with --prefs; candidates:')
            for p in paths:print(p)
            raise ValueError('Cannot identify exactly one active SkyrimPrefs.ini')
        path=paths[0];print(f'{path}\n[Display]\niSize W={w}\niSize H={h}\nbFull Screen=0\nbBorderless=1')
        if not a.apply:print('Preview only. Close Skyrim, then repeat with --apply.');return
        backup=apply(path,w,h);print(f'Updated. Restore by copying {backup} over {path}' if backup else 'Already configured; no write necessary.')
    except (OSError,ValueError,TypeError,AttributeError) as e:ap.exit(1,f'Error: {e}\n')
if __name__=='__main__':main()
