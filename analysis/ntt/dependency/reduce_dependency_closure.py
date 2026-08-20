#!/usr/bin/env python3
"""Reduce observation-only Ara dependency trace; no PC-based attribution."""
from pathlib import Path
from collections import defaultdict
import csv, re, statistics

ROOT=Path(__file__).resolve().parents[1]
CFG={"K0":61017,"H4":61055}
EV=re.compile(r"ARA_DEP_(\w+)\s+(.*)")
KV=re.compile(r"(\w+)=([^\s]+)")
ST=re.compile(r"ARA_NTT_STAGE stage=(\d+) start=(\d+) end=(\d+) cycles=(\d+)")

def pct(a,p):
    if not a:return "UNRESOLVED"
    a=sorted(a); return a[round((len(a)-1)*p)]
def stats(a):
    if not a:return ["UNRESOLVED"]*6
    return [len(a),f"{statistics.mean(a):.3f}",pct(a,.5),pct(a,.9),pct(a,.99),max(a)]
def stage(c,win):
    for s,b,e in win:
        if b<=c<=e:return s
    return "OUTSIDE"
def load(ver):
    p=ROOT/ver/'run.log'; stages=[]; result=defaultdict(list); wb=defaultdict(list); rel=defaultdict(list); arms=[]; src={}; vrf={}; issue={}; summ=[]
    for line in p.open(errors='replace'):
        m=ST.search(line)
        if m: stages.append(tuple(map(int,m.groups())))
        m=EV.search(line)
        if not m: continue
        typ,tail=m.groups(); d=dict(KV.findall(tail))
        if typ=='SUMMARY':summ.append(d); continue
        if 'cycle' not in d:continue
        c=int(d['cycle'])
        if typ in ('RESULT_READY','WRITEBACK','SCORE_RELEASE'):
            gid=d.get('gid');
            if gid: {'RESULT_READY':result,'WRITEBACK':wb,'SCORE_RELEASE':rel}[typ][gid].append(c)
        elif typ=='EDGE_ARM': arms.append(d|{'cycle':c})
        elif typ in ('SOURCE_READY','VRF_SOURCE_VALID','OPERAND_ISSUED'):
            k=(d['producer_gid'],d['consumer_gid'],d['queue'])
            {'SOURCE_READY':src,'VRF_SOURCE_VALID':vrf,'OPERAND_ISSUED':issue}[typ].setdefault(k,[]).append(c)
    assert [(x[0]) for x in stages]==list(range(12)), f'{ver}: marker order/count invalid: {stages}'
    win=[(s,b-CFG[ver],e-CFG[ver]) for s,b,e,_ in stages]
    # Pair each arm with the first subsequent source-ready on the same identity/key.
    samples=[]; used=defaultdict(int)
    for a in arms:
        k=(a['producer_gid'],a['consumer_gid'],a['queue']); i=used[k]
        ss=src.get(k,[])
        if i>=len(ss):continue
        s=ss[i]; used[k]+=1
        vv=vrf.get(k,[]); ii=issue.get(k,[])
        v=next((x for x in vv if x>=s),None); q=next((x for x in ii if x>=s),None)
        pr=[x for x in result.get(a['producer_gid'],[]) if x<=s]
        pw=[x for x in wb.get(a['producer_gid'],[]) if x<=s]
        pl=[x for x in rel.get(a['producer_gid'],[]) if x<=s]
        samples.append(dict(version=ver,stage=stage(a['cycle'],win),queue=int(a['queue']),arm=a['cycle'],source=s,vrf=v,issued=q,
          result=max(pr) if pr else None,writeback=max(pw) if pw else None,release=max(pl) if pl else None))
    return stages, summ, samples

allrows=[]; ident=[]
for ver in CFG:
    stages,summ,samps=load(ver); allrows+=samps
    for d in summ:
        ident.append([ver,d.get('lane'),d.get('alloc'),d.get('done'),d.get('id_alias'),d.get('unmatched'),d.get('edge_armed'),d.get('ambiguous'),d.get('source_ready'),d.get('operand_issued'),'PASS' if d.get('id_alias')=='0' and d.get('unmatched')=='0' else 'FAIL'])
    # Marker validation included once per stage/lane-independent.
    for s,b,e,n in stages: ident.append([ver,f'MARKER_{s}',b,e,s,n,'','','','','PASS' if e-b==n else 'FAIL'])

def emit(path, groups):
    with path.open('w',newline='') as f:
        w=csv.writer(f); w.writerow(['version','stage','queue','metric','count','mean_cycles','p50','p90','p99','max'])
        for (v,s,q),rs in sorted(groups.items(), key=str):
            fields={'arm_to_source':[r['source']-r['arm'] for r in rs],
              'result_ready_to_source':[r['source']-r['result'] for r in rs if r['result'] is not None],
              'result_ready_to_writeback':[r['writeback']-r['result'] for r in rs if r['result'] is not None and r['writeback'] is not None],
              # `result_written_q` is sampled in a different sequential region than
              # the result request handshake.  A negative observation therefore has
              # no causal interpretation and is deliberately rejected.
              'writeback_to_score_release':[r['release']-r['writeback'] for r in rs if r['release'] is not None and r['writeback'] is not None and r['release']>=r['writeback']],
              'score_release_to_source':[r['source']-r['release'] for r in rs if r['release'] is not None],
              'source_to_vrf_valid':[r['vrf']-r['source'] for r in rs if r['vrf'] is not None],
              'vrf_valid_to_operand_issued':[r['issued']-r['vrf'] for r in rs if r['issued'] is not None and r['vrf'] is not None],
              'source_to_operand_issued':[r['issued']-r['source'] for r in rs if r['issued'] is not None]}
            for m,a in fields.items():w.writerow([v,s,q,m,*stats(a)])
g=defaultdict(list); gs=defaultdict(list)
for r in allrows:g[(r['version'],'ALL',r['queue'])].append(r); gs[(r['version'],r['stage'],r['queue'])].append(r)
emit(ROOT/'edge_latency.csv',g); emit(ROOT/'stage_edge_latency.csv',gs)
with (ROOT/'identity_validation.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow(['version','scope','alloc_or_start','done_or_end','id_alias','unmatched','edge_armed','ambiguous','source_ready','operand_issued','validation']);w.writerows(ident)
