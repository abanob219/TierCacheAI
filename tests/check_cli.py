import json
import subprocess
from collections import defaultdict

def cli(*args, ok=True):
    p = subprocess.run(["./build/tiercache", *map(str,args)], capture_output=True, text=True)
    assert (p.returncode == 0) == ok, (p.returncode,p.stderr)
    return p.stdout

data = "build/cli.blocks"
cli("generate",data,128,256,31)
rows = json.loads(cli("benchmark",data,300,5))
assert len(rows) == 48
checks = defaultdict(set)
for r in rows:
    checks[r["workload"]].add(r["checksum"])
    assert r["requests"] == r["hits"] + r["misses"] == 300
    assert r["demand_loads"] == r["misses"]
    assert r["peak_resident"] <= r["capacity_blocks"]
    assert r["read_bytes"] == (r["demand_loads"]+r["prefetch_loads"])*256
    assert r["prefetch_loads"] == r["prefetch_useful"]+r["prefetch_wasted"]+r["prefetch_unconsumed"]
    assert r["prefetch_attempts"] == r["prefetch_loads"]+r["prefetch_existing"]
    assert r["evictions"] == r["demand_loads"]+r["prefetch_loads"]-r["peak_resident"]
    assert r["read_ns"] <= r["elapsed_ns"]
assert all(len(s)==1 for s in checks.values()), checks
cli("run",data,"mixed","lru",0,20,0,5,ok=False)
cli("run",data,"unknown","lru",16,20,0,5,ok=False)
cli("run",data,"mixed","bad",16,20,0,5,ok=False)
cli("generate",data,128,63,31,ok=False)
print("CLI tests passed: 48 configurations, checksum equivalence, metric identities, bad inputs.")
