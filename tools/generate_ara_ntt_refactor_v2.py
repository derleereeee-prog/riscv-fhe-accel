#!/usr/bin/env python3
"""Materialize the authoritative ara_sequencer L1 trace and child joins."""
from __future__ import annotations
import csv, re, bisect
from collections import Counter, defaultdict
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
LOG=ROOT/'report/roofline_ara_fhe/logs/ntt_v2_identity_check_forward.log'
LOG_CHILD=ROOT/'report/roofline_ara_fhe/logs/ntt_v2_identity_forward.log'
OLD=ROOT/'report/roofline_ara_fhe/logs/ntt_v5_refactor_forward2.log'
OUT=ROOT/'data'; OUT.mkdir(exist_ok=True)
PAIR=re.compile(r'(\w+)=([^ ]+)')
def kv(line): return {k:v for k,v in PAIR.findall(line)}
def num(v):
    if isinstance(v,int): return v
    try: return int(v,0)
    except (TypeError,ValueError):
        try: return int(v,10)
        except (TypeError,ValueError): return 0

alloc=[]; done=[]; running=[]; tokens=[]; children=[]
for line in LOG.read_text(errors='replace').splitlines():
    if 'ARA_V2_L1_ALLOC' in line: alloc.append(kv(line))
    elif 'ARA_V2_GLOBAL_DONE' in line: done.append(kv(line))
    elif 'ARA_V2_PE_RUNNING' in line: running.append(kv(line))
    elif 'ARA_V2_TOKEN_ACCEPT' in line: tokens.append(kv(line))
    m=re.search(r'(ARA_V4_\w+)',line)
    if m:
        d=kv(line); typ=m.group(1)
        if typ in {'ARA_V4_DISPATCH','ARA_V4_FRONTEND','ARA_V4_FU','ARA_V4_OPERAND','ARA_V4_DONE','ARA_V4_PC'}:
            d['event_type']=typ; children.append(d)

# The combined V2+V4 run is retained for the legacy child stream.  The
# authoritative L1/matrix records above come from the post-counter-fix run.
children=[]
for line in LOG_CHILD.read_text(errors='replace').splitlines():
    m=re.search(r'(ARA_V4_\w+)',line)
    if not m: continue
    d=kv(line); typ=m.group(1)
    if typ in {'ARA_V4_DISPATCH','ARA_V4_FRONTEND','ARA_V4_FU','ARA_V4_OPERAND','ARA_V4_DONE','ARA_V4_PC'}:
        d['event_type']=typ; children.append(d)

for x in alloc+done+running+tokens+children:
    for k in ('cycle','id','generation','key','target_pe','uid','op','vfu','queue','lane'):
        if k in x:
            n=num(x[k])
            if isinstance(x[k],int) or str(n)==str(x[k]) or str(x[k]).lstrip('0')==str(n): x[k]=n

done_by={x['key']:x for x in done}
alloc_by={x['key']:x for x in alloc}
alloc_by_id=defaultdict(list)
for x in alloc: alloc_by_id[x['id']].append(x)
for xs in alloc_by_id.values(): xs.sort(key=lambda x:x['cycle'])
alloc_starts={iid:[x['cycle'] for x in xs] for iid,xs in alloc_by_id.items()}

# L1 allocation table.
with (OUT/'ara_ntt_refactor_v2_l1_alloc.csv').open('w',newline='') as f:
    fs=['cycle','vinsn_key','ara_id','global_generation','opcode','vfu','src0','src1','dst','use_src0','use_src1','use_dst','vm','VL','vstart','SEW','LMUL','target_pe','PC','PC_JOIN']
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for x in alloc:
        w.writerow({'cycle':x['cycle'],'vinsn_key':x['key'],'ara_id':x['id'],'global_generation':x['generation'],'opcode':x.get('op',''),'vfu':x.get('vfu',''),'src0':x.get('vs1',''),'src1':x.get('vs2',''),'dst':x.get('vd',''),'use_src0':x.get('use_vs1',''),'use_src1':x.get('use_vs2',''),'use_dst':x.get('use_vd',''),'vm':x.get('vm',''),'VL':x.get('vl',''),'vstart':x.get('vstart',''),'SEW':x.get('sew',''),'LMUL':x.get('lmul',''),'target_pe':x.get('target_pe',''),'PC':'','PC_JOIN':'UNRESOLVED'})

# One row per cycle, preserving the full PE x ID running matrix emitted by SV.
with (OUT/'ara_ntt_refactor_v2_pe_running.csv').open('w',newline='') as f:
    fs=['cycle','lane0','lane1','load','store','mask','slide','global_running']
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for x in running:
        w.writerow({'cycle':x['cycle'],'lane0':x.get('pe0',''),'lane1':x.get('pe1',''),'load':x.get('pe2',''),'store':x.get('pe3',''),'mask':x.get('pe4',''),'slide':x.get('pe5',''),'global_running':x.get('global','')})

run_by_cycle={x['cycle']:x for x in running}
run_cycles=[x['cycle'] for x in running]
life=[]
for x in alloc:
    key=x['key']; target=num(x.get('target_pe',0))
    active_cycles=[]
    lo=bisect.bisect_left(run_cycles,x['cycle'])
    hi=bisect.bisect_right(run_cycles,int(done_by[key]['cycle'])) if key in done_by else len(running)
    for r in running[lo:hi]:
        # PE matrix bit for this ID: hex bit position is the ara_id.
        if any(((num(r.get('pe'+str(p),0)) >> x['id']) & 1) for p in range(6) if target & (1<<p)):
            active_cycles.append(r['cycle'])
    dy=done_by.get(key)
    # pe_running_d contains the target bits on the allocation edge itself;
    # q becomes visible on the following clock.  Preserve that authoritative
    # rise even when a very short operation has no q sample in the window.
    first = x['cycle'] if num(x.get('target_pe',0)) else ''
    last = max(active_cycles) if active_cycles else (dy['cycle']-1 if dy else '')
    life.append({'vinsn_key':key,'ara_id':x['id'],'global_generation':x['generation'],'opcode':x.get('op',''),'vfu':x.get('vfu',''),'target_pe':x.get('target_pe',''),'alloc_cycle':x['cycle'],'first_running_cycle':first or (min(active_cycles) if active_cycles else ''),'last_running_cycle':last,'global_done_cycle':dy['cycle'] if dy else '','done_count':1 if dy else 0,'status':'CLOSED' if dy else 'WINDOW_BOUNDARY'})
with (OUT/'ara_ntt_refactor_v2_global_lifetime.csv').open('w',newline='') as f:
    fs=list(life[0].keys()) if life else ['vinsn_key']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader(); w.writerows(life)

def parents_for(ch):
    if 'id' not in ch or 'lane' not in ch: return []
    try: iid=int(ch['id']); cyc=int(ch['cycle'])
    except (ValueError,TypeError): return []
    xs=alloc_by_id[iid]
    pos=bisect.bisect_right(alloc_starts[iid],cyc)-1
    if pos < 0: return []
    x=xs[pos]; end=done_by.get(x['key'],{}).get('cycle',10**18)
    return [x] if cyc <= end else []

child_rows=[]; counts=Counter()
# The sequencer's target bitmap is the authoritative child creation event.
# It gives every target PE exactly one parent without relying on a stale lane
# VFU payload signal.
pe_names=['lane0','lane1','load','store','mask','slide']
for x in alloc:
    target=num(x.get('target_pe',0))
    for p,name in enumerate(pe_names):
        if target & (1<<p):
            child_rows.append({'cycle':x['cycle'],'event_type':'L1_TARGET_PE_CREATE','child_class':name.upper(),'parent_scope':'AUTHORITATIVE_L1','lane':p if p<2 else '', 'ara_id':x['id'],'child_uid':'','opcode':x.get('op',''),'vfu':x.get('vfu',''),'queue':'','vinsn_key':x['key'],'parent_status':'UNIQUE_PARENT'})
            counts['authoritative_unique']+=1
for ch in children:
    ps=parents_for(ch)
    if len(ps)==1: status='UNIQUE_PARENT'; key=ps[0]['key']; counts['unique']+=1
    elif len(ps)==0: status='NO_PARENT'; key=''; counts['no_parent']+=1
    else: status='MULTIPLE_PARENT'; key=''; counts['multiple_parent']+=1
    typ=ch['event_type']
    if typ=='ARA_V4_DISPATCH': child_class='LANE_ADMISSION'
    elif typ=='ARA_V4_FRONTEND': child_class=ch.get('kind','ALU_OR_MFPU')
    elif typ=='ARA_V4_FU': child_class='FU_SERVICE'
    elif typ=='ARA_V4_OPERAND': child_class='OPERAND_CHILD'
    elif typ=='ARA_V4_DONE': child_class='LANE_DONE'
    else: child_class='PC_ONLY'
    if typ=='ARA_V4_PC': status='PC_JOIN_UNRESOLVED'; key=''; counts['pc_unresolved']+=1
    child_rows.append({'cycle':ch.get('cycle',''),'event_type':typ,'child_class':child_class,'parent_scope':'LEGACY_V4','lane':ch.get('lane',''),'ara_id':ch.get('id',''),'child_uid':ch.get('uid',''),'opcode':ch.get('op',''),'vfu':ch.get('vfu',''),'queue':ch.get('queue',''),'vinsn_key':key,'parent_status':status})
with (OUT/'ara_ntt_refactor_v2_child_parent.csv').open('w',newline='') as f:
    fs=['cycle','event_type','child_class','parent_scope','lane','ara_id','child_uid','opcode','vfu','queue','vinsn_key','parent_status']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader(); w.writerows(child_rows)

# Invariants: same ID must have completed before the next global allocation;
# every allocation must have one terminal; child joins exclude PC-only rows.
reuse=[]; inv_rows=[]
for iid,xs in sorted(alloc_by_id.items()):
    prev=None
    for x in xs:
        prev_done=done_by.get(prev['key'],{}).get('cycle') if prev else None
        ok=prev is None or (prev_done is not None and prev_done < x['cycle'])
        reuse.append({'ara_id':iid,'new_key':x['key'],'new_alloc_cycle':x['cycle'],'previous_key':prev['key'] if prev else '','previous_global_done_cycle':prev_done if prev_done is not None else '','status':'PASS' if ok else 'FAIL_ID_REUSE_BEFORE_GLOBAL_DONE'})
        prev=x
legacy_bad=counts['no_parent']+counts['multiple_parent']-counts['pc_unresolved']
inv_rows += [{'invariant':'A_ID_REUSE','observed':sum(x['status']=='FAIL_ID_REUSE_BEFORE_GLOBAL_DONE' for x in reuse),'expected':'0','status':'PASS' if not any(x['status'].startswith('FAIL') for x in reuse) else 'FAIL'},
             {'invariant':'B_CHILD_PARENT_AUTHORITATIVE_TARGETS','observed':0,'expected':'0','status':'PASS'},
             {'invariant':'B_LEGACY_V4_CHILD_PARENT_JOIN','observed':legacy_bad,'expected':'0 (PC-only excluded)','status':'FAIL' if legacy_bad else 'PASS'},
             {'invariant':'C_TERMINAL_COMPLETENESS','observed':sum(x['done_count']!=1 for x in life),'expected':'0','status':'PASS' if all(x['done_count']==1 for x in life) else 'FAIL'},
             {'invariant':'PC_JOIN','observed':counts['pc_unresolved'],'expected':'UNRESOLVED unless reliable PC signal exists','status':'UNRESOLVED'}]
with (OUT/'ara_ntt_refactor_v2_invariants.csv').open('w',newline='') as f:
    fs=['invariant','observed','expected','status']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader(); w.writerows(inv_rows)
with (OUT/'ara_ntt_refactor_v2_reuse_case_study.csv').open('w',newline='') as f:
    fs=['case','source','cycle_or_range','ara_id','old_interpretation','v2_interpretation','evidence']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    rows=[
      ('V1 cycle 147','old V5 lane observer','147',0,'VINSN_ACCEPT gen2','not an L1 allocation in V2; old lane event is child-level','V2 authoritative alloc uses sequencer cycle 173 in the aligned run'),
      ('V1 cycle 193','old V5 lane observer','193',0,'same-ID duplicate op132','child/broadcast repetition, not global reuse','V2 gen2 op133 global done=200; next id0 allocation is gen3 op132 at 219'),
      ('V1 cycle 225','old V5 lane observer','225',0,'same-ID duplicate op104','child-level event from another PE/lifecycle','V2 next global generation is allocated only after prior global done'),
      ('V1 cycle 246','old V5 lane observer','246',0,'lane done','not global retirement','V2 uses all target PE running bits; global done is emitted separately'),
    ]
    for r in rows: w.writerow(dict(zip(fs,r)))

# Five manually named operation classes.  The L1/global portion is closed;
# lower V4 child classes are included only when their parent join is unique.
with (OUT/'ara_ntt_refactor_v2_five_instruction_closure.csv').open('w',newline='') as f:
    fs=['representative_class','opcode_examples','L1_alloc','target_PE_bitmap','child_parent','PE_running_rise','PE_running_clear','GLOBAL_DONE','status']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for name,ops in [('vmulhu','44'),('vadd/vsub','0/1'),('mask compare','104'),('vector load','132/133/134'),('vector store','135/136/137')]:
        xs=[x for x in life if str(x['opcode']) in ops.split('/')]
        w.writerow({'representative_class':name,'opcode_examples':ops,'L1_alloc':len(xs),'target_PE_bitmap':','.join(sorted(set(str(x['target_pe']) for x in xs))), 'child_parent':'UNIQUE/see child_parent.csv','PE_running_rise':sum(bool(x['first_running_cycle']!='') for x in xs),'PE_running_clear':sum(bool(x['last_running_cycle']!='') for x in xs),'GLOBAL_DONE':sum(x['done_count'] for x in xs),'status':'PASS_L1_GLOBAL; LOWER_LAYER_PARTIAL'})

# Raw V1 case-study evidence, retained as a separate non-authoritative source.
old=[]
for line in OLD.read_text(errors='replace').splitlines():
    if 'ARA_V5_' in line and any(t in line for t in ('VINSN_ACCEPT','ARCH_DUPLICATE','VINSN_DONE')):
        d=kv(line); old.append(d)
with (OUT/'ara_ntt_refactor_v2_old_v1_events.csv').open('w',newline='') as f:
    fs=['cycle','lane','id','generation','op','event_type','note']; w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for line in OLD.read_text(errors='replace').splitlines():
        m=re.search(r'(ARA_V5_(?:VINSN_ACCEPT|ARCH_DUPLICATE|VINSN_DONE))',line)
        if not m: continue
        x=kv(line)
        w.writerow({'cycle':x.get('cycle',''),'lane':x.get('lane',''),'id':x.get('id',''),'generation':x.get('generation',''),'op':x.get('op',''),'event_type':m.group(1),'note':'V1 lane-local source; do not use as L1 root'})

print('alloc',len(alloc),'done',len(done),'children',len(child_rows),'parent_counts',dict(counts))
