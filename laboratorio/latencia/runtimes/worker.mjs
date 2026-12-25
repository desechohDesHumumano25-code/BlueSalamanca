import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {spawnSync} from 'node:child_process';
import {createInterface} from 'node:readline';
const base = new URL('.',import.meta.url);
let chart;
function task(line) {
  const [op,arg]=line.trim().split(/\s+/);
  if (op==='noop') return 'ok';
  if (op==='cpu') {
    let x=1; const n=Number(arg);
    for(let i=0;i<n;i++) x=(Math.imul(1664525,x)+1013904223)>>>0;
    return String(x);
  }
  if(op==='json') {
    let sum=0;
    for (const r of JSON.parse(chart)) if(r.active) sum+=r.score+r.id;
    return String(sum);
  }
  if(op==='file') return createHash('sha256').update(readFileSync(new URL('fixture.bin',base))).digest('hex');
  if(op==='spawn') {
    const r=spawnSync('/usr/bin/printf',['bridge_ok'],{encoding:'utf8'});
    if(r.status!==0||r.error)throw Error(r.error||r.stderr);
    return r.stdout;
  }
  throw Error(op);
}
if(process.argv[2]==='serve') {
  chart=readFileSync(new URL('fixture.json',base),'utf8');
  console.log('ready');
  for await(const line of createInterface({input:process.stdin,crlfDelay:Infinity})) {
    if(line.trim()==='quit')break;
    console.log(task(line));
  }
} else {
  if(process.argv[2]==='json')chart=readFileSync(new URL('fixture.json',base),'utf8');
  console.log(task(process.argv.slice(2).join(' ')));
}
