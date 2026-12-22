import json, subprocess, sys, concurrent.futures
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def run(p):
    try:
        r=subprocess.run([sys.executable,str(p)],cwd=ROOT,capture_output=True,text=True,timeout=45)
        return dict(test=p.name,status='pass' if r.returncode==0 else 'fail',output=r.stdout+r.stderr)
    except subprocess.TimeoutExpired:
        return dict(test=p.name,status='timeout')
if __name__=='__main__':
    tests=sorted(p for p in (ROOT/'ci').glob('test_*.py') if p.name!='test_gpu.py')
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        results=list(pool.map(run,tests))
    Path('regression-results.json').write_text(json.dumps(results,indent=2))
    for r in results: print(r['test'],r['status'])
    sys.exit(any(r['status']!='pass' for r in results))
