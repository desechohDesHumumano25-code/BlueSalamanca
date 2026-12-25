import sys, json, hashlib, subprocess
from pathlib import Path

base=Path(__file__).resolve().parent
chart=None
def task(line):
    op,*args=line.split()
    if op == 'noop': return 'ok'
    if op == 'cpu':
        x=1
        for i in range(int(args[0])): x=(1664525*x+1013904223)&0xffffffff
        return str(x)
    if op == 'json':
        obj=json.loads(chart)
        return str(sum(row['score']+row['id'] for row in obj if row['active']))
    if op == 'file': return hashlib.sha256((base/'fixture.bin').read_bytes()).hexdigest()
    if op == 'spawn':
        return subprocess.check_output(['/usr/bin/printf','bridge_ok']).decode('ascii')
    raise ValueError(op)
if sys.argv[1:]==['serve']:
    chart=(base/'fixture.json').read_bytes()
    print('ready',flush=True)
    for line in sys.stdin:
        if line.strip()=='quit': break
        print(task(line),flush=True)
else:
    if sys.argv[1]=='json': chart=(base/'fixture.json').read_bytes()
    print(task(' '.join(sys.argv[1:])))
