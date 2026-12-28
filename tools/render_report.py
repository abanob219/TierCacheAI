#!/usr/bin/env python3
"""Create a self-contained benchmark explorer from TierCacheAI JSON."""
import json,sys
from pathlib import Path
if len(sys.argv)!=3:
    raise SystemExit("Usage: render_report.py INPUT.json OUTPUT.html")
rows=json.loads(Path(sys.argv[1]).read_text())
data=json.dumps(rows,separators=(",",":")).replace("<","\\u003c")
template='''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>TierCacheAI | memory hierarchy lab</title>
<style>
:root{color-scheme:dark;--bg:#101622;--panel:#192333;--muted:#a7b8d0;--cyan:#57d9d5;--amber:#e7bc69}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:#eef4fc;font:16px/1.6 system-ui,sans-serif}
main{max-width:1150px;margin:auto;padding:28px}header{padding:22px 0 30px;border-bottom:1px solid #38465a}
.eyebrow{letter-spacing:.16em;color:var(--cyan);font-size:.8em;font-weight:700}
h1{font-size:clamp(2rem,5vw,3.2rem);margin:5px 0;font-weight:720;line-height:1.1}h2{font-size:1.2rem;margin:0 0 15px}
p{color:var(--muted)}.controls{display:flex;flex-wrap:wrap;gap:16px;margin:24px 0}label{font-size:.85em;color:var(--muted);display:block}
select{display:block;background:var(--panel);color:inherit;border:1px solid #4a5b73;padding:9px 12px;border-radius:7px;font:inherit;min-width:140px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(265px,1fr));gap:14px}
.card{background:var(--panel);border:1px solid #283c55;border-radius:12px;padding:19px}
.bar{height:15px;background:#29394c;border-radius:4px;overflow:hidden;margin:5px 0 14px}.fill{height:100%;background:var(--cyan);min-width:0}.fill.amber{background:var(--amber)}
small{color:var(--muted)}.table{overflow:auto;margin-top:24px}table{border-collapse:collapse;width:100%;text-align:right;font-size:.9em;white-space:nowrap}th,td{padding:10px;border-bottom:1px solid #34445e}th:first-child,td:first-child{text-align:left}th{color:var(--muted);font-weight:500}footer{font-size:.85em;margin-top:25px}
</style></head><body><main><header><div class="eyebrow">SYSTEMS ENGINEERING · MEASURED SYNTHETIC WORKLOADS</div>
<h1>TierCacheAI</h1><p>Explore the tradeoffs between RAM-sized block caches, storage reads, eviction policies and speculative read-ahead. All variants validate every block.</p></header>
<div class="controls"><label>Workload<select id="work"></select></label><label>Capacity, blocks<select id="cap"></select></label><label>Metric<select id="metric"><option value="hit">Demand hit rate (%)</option><option value="io">Reader bytes (MiB)</option><option value="lat">Total elapsed (ms)</option></select></label></div>
<div id="summary" class="grid"></div>
<section class="card table"><h2>Detailed comparison</h2><table><thead><tr><th>Policy / prefetch</th><th>Hit rate</th><th>Demand misses</th><th>Evictions</th><th>Read MiB</th><th>Useful PF</th><th>Wasted PF</th><th>Pending PF</th><th>Elapsed ms</th><th>Demand μs/req</th></tr></thead><tbody id="body"></tbody></table></section>
<footer><p>Logical reads are bytes returned by the file reader, not physical disk traffic. Prefetch runs synchronously; elapsed time includes validation and prefetch. The OS page cache is uncontrolled. Timings are one local measurement, not portable performance claims. No model inference or actual GPU memory is involved.</p><p id="verify"></p></footer>
<script id="dataset" type="application/json">DATA_TOKEN</script><script>
const rows=JSON.parse(document.getElementById('dataset').textContent);
const $=id=>document.getElementById(id);
const uniq=x=>[...new Set(x)];
for(const [id,vals] of [['work',uniq(rows.map(r=>r.workload))],['cap',uniq(rows.map(r=>r.capacity_blocks))]]){
  for(const v of vals){const o=document.createElement('option');o.value=v;o.textContent=v;$(id).appendChild(o)}
}
const num=n=>Number(n).toLocaleString(undefined,{maximumFractionDigits:2});
const hit=r=>100*r.hits/r.requests;
const io=r=>r.read_bytes/1048576;
const lat=r=>r.elapsed_ns/1e6;
const pct=r=>num(hit(r))+'%';
const label=r=>r.policy.toUpperCase()+' / '+(r.prefetch?'prefetch':'demand only');
function draw(){
  const q=rows.filter(r=>r.workload===$('work').value&&r.capacity_blocks===Number($('cap').value));
  const m=$('metric').value,fn={hit,io,lat}[m],units={hit:'%',io:' MiB',lat:' ms'}[m];
  const max=m==='hit'?100:Math.max(1,...q.map(fn));
  $('summary').replaceChildren();$('body').replaceChildren();
  for(const r of q){
    const card=document.createElement('div');card.className='card';
    const title=document.createElement('h2');title.textContent=label(r);card.appendChild(title);
    const value=document.createElement('strong');value.textContent=num(fn(r))+units;card.appendChild(value);
    const bar=document.createElement('div');bar.className='bar';const fill=document.createElement('div');fill.className='fill'+(r.prefetch?' amber':'');fill.style.width=(100*fn(r)/max)+'%';bar.appendChild(fill);card.appendChild(bar);
    const meta=document.createElement('small');meta.textContent=num(r.capacity_payload_bytes/1048576)+' MiB reserved payload · '+num(r.peak_resident)+' peak blocks';card.appendChild(meta);$('summary').appendChild(card);
    const tr=document.createElement('tr');
    for(const x of [label(r),pct(r),num(r.misses),num(r.evictions),num(io(r)),num(r.prefetch_useful),num(r.prefetch_wasted),num(r.prefetch_unconsumed),num(lat(r)),num(r.demand_ns/r.requests/1000)]){
      const td=document.createElement('td');td.textContent=x;tr.appendChild(td);}
    $('body').appendChild(tr);
  }
  $('verify').textContent='Trace checksum agreement: '+(uniq(q.map(r=>r.checksum)).length===1?'PASS':'FAIL')+' · '+num(q[0].requests)+' demand requests per variant · '+num(q[0].dataset_blocks)+' dataset blocks.';
}
['work','cap','metric'].forEach(id=>$(id).addEventListener('change',draw));draw();
</script></main></body></html>'''
Path(sys.argv[2]).write_text(template.replace("DATA_TOKEN",data))
