#!/usr/bin/env python3
"""Normalize the observation-only V5 run into stable CSV products.

This intentionally preserves unresolved joins as UNRESOLVED/PARTIAL instead of
inferring identity from cycle proximity.
"""
import csv, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
REPORT = ROOT / "report" / "roofline_ara_fhe"
log = Path(sys.argv[1]) if len(sys.argv) > 1 else REPORT / "logs" / "ntt_v5_forward.log"

def write(name, fields, rows):
    with (DATA / name).open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader()
        for row in rows: w.writerow({k: row.get(k, "UNRESOLVED") for k in fields})

def read_csv(name):
    p = DATA / name
    return list(csv.DictReader(p.open())) if p.exists() else []

# V5 unified event schema.  V4 events are retained as provenance with explicit
# PARTIAL identity; V5 alloc/release/alias records carry generation.
event_fields = ["cycle","event_type","global_uid","stage","butterfly","node","PC","ara_id","generation","lane","EG","src","vreg","bank","queue","FU","address","mem_uid","reason","value","status"]
events = []
if log.exists():
    for line in log.read_text(errors="replace").splitlines():
        m = re.search(r"ARA_V5_ALLOC lane=(\d+) cycle=(\d+) gid=(\d+) id=(\d+) generation=(\d+) op=(\d+) vfu=(\d+) vs1=(\d+) vs2=(\d+) vd=(\d+).*vl=(\d+) vstart=(\d+)", line)
        if m:
            lane, cyc, gid, aid, gen, op, vfu, vs1, vs2, vd, vl, vs = m.groups()
            events.append(dict(cycle=cyc,event_type="ALLOC",global_uid=gid,lane=lane,ara_id=aid,generation=gen,vreg=f"vs1={vs1};vs2={vs2};vd={vd}",value=f"op={op};vfu={vfu};vl={vl};vstart={vs}",status="V5_GENERATION"))
            continue
        m = re.search(r"ARA_V5_UID_ALIAS lane=(\d+) cycle=(\d+) id=(\d+) old_gid=(\d+) gen=(\d+) op=(\d+) vfu=(\d+)", line)
        if m:
            lane,cyc,aid,old,gen,op,vfu=m.groups()
            events.append(dict(cycle=cyc,event_type="UID_ALIAS",global_uid=old,lane=lane,ara_id=aid,generation=gen,value=f"op={op};vfu={vfu}",status="V5_INVALID"))
            continue
        m = re.search(r"ARA_V5_RELEASE lane=(\d+) cycle=(\d+) gid=(\d+) id=(\d+) generation=(\d+) kind=(\w+)", line)
        if m:
            lane,cyc,gid,aid,gen,kind=m.groups()
            events.append(dict(cycle=cyc,event_type="RELEASE",global_uid=gid,lane=lane,ara_id=aid,generation=gen,FU=kind,status="V5_GENERATION"))
            continue
        m = re.search(r"ARA_V5_RELEASE_WITHOUT_ALLOC lane=(\d+) cycle=(\d+) id=(\d+) kind=(\w+)", line)
        if m:
            lane,cyc,aid,kind=m.groups()
            events.append(dict(cycle=cyc,event_type="RELEASE_WITHOUT_ALLOC",lane=lane,ara_id=aid,FU=kind,status="V5_INVALID"))

# Keep representative V4 lifecycle events in the same database.
for row in read_csv("ara_ntt_v4_dynamic_ops.csv"):
    if row.get("record_type") != "event": continue
    events.append(dict(cycle=row.get("monitor_cycle"),event_type=row.get("kind"),global_uid=row.get("dynamic_uid"),lane=row.get("lane"),ara_id=row.get("ara_id"),stage=row.get("stage"),butterfly=row.get("butterfly_id"),PC=row.get("pc"),status="V4_PROVENANCE_PARTIAL"))
write("ara_ntt_v5_events.csv", event_fields, events)

# Static A-P map is exact for the stage-9 body; other stages are listed from
# their dump body pattern and explicitly marked as requiring dynamic stage join.
v3 = read_csv("ara_ntt_v3_instruction_map.csv")
sm_fields = ["stage","butterfly","node","PC","instruction","opclass","FU","src_vregs","dst_vreg","mask_use","identity_status"]
sm=[]
for st in range(10):
    for r in v3:
        if r.get("node") not in {"A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","OUT0","OUT1"}: continue
        sm.append(dict(stage=st,butterfly="0..63",node=r.get("node"),PC=r.get("pc"),instruction=r.get("rvv_instruction"),opclass=r.get("mathematical_role"),FU=r.get("fu"),src_vregs=r.get("src_vregs"),dst_vreg=r.get("dst_vreg"),mask_use="yes" if ".t" in r.get("rvv_instruction","") else "no",identity_status="STAGE9_EXACT" if st==9 else "STATIC_PATTERN_ONLY"))
write("ara_ntt_v5_static_map.csv", sm_fields, sm)

# Lifetime and edge products remain conservative until Ara ID generation and
# producer-to-consumer joins are proven for all segmented dispatches.
life_fields=["global_uid","lane","ara_id","generation","dispatch_cycle","request_cycle","operand_ready_cycle","fu_accept_cycle","done_cycle","wb_cycle","release_cycle","status","reason"]
life=[]; alloc={}
for e in events:
    if e.get("event_type")=="ALLOC": alloc[e.get("global_uid")]=e
    elif e.get("event_type")=="RELEASE" and e.get("global_uid") in alloc:
        a=alloc[e["global_uid"]]; life.append(dict(global_uid=e["global_uid"],lane=a.get("lane"),ara_id=a.get("ara_id"),generation=a.get("generation"),dispatch_cycle=a.get("cycle"),release_cycle=e.get("cycle"),done_cycle=e.get("cycle"),status="PARTIAL",reason="requester/operand/FU/WB joins not all keyed"))
for gid,a in alloc.items():
    if not any(x.get("global_uid")==gid for x in life): life.append(dict(global_uid=gid,lane=a.get("lane"),ara_id=a.get("ara_id"),generation=a.get("generation"),dispatch_cycle=a.get("cycle"),status="OPEN_AT_WINDOW_END",reason="no matching release"))
write("ara_ntt_v5_instruction_lifetime.csv", life_fields, life)

edge_fields=["edge_type","producer_uid","consumer_uid","producer_event","consumer_event","latency","stage","butterfly","node","status","evidence"]
write("ara_ntt_v5_dependency_edges.csv",edge_fields,[dict(edge_type="RAW",latency="UNRESOLVED",status="UNRESOLVED",evidence="producer GID is not exported by scoreboard")])
write("ara_ntt_v5_resource_edges.csv",edge_fields,[dict(edge_type="FU_SERIALIZATION",latency="UNRESOLVED",status="PARTIAL",evidence="aggregate MFPU/ALU accepts only")])
write("ara_ntt_v5_critical_path.csv",["stage","start_cycle","end_cycle","path_type","edge_count","cycles","status","evidence"],[dict(stage=i,status="UNRESOLVED",evidence="dynamic DAG identity gate not closed") for i in range(10)])

# Derived/aggregate products from V4, with no invented per-instruction values.
for out, src in [("ara_ntt_v5_fu_state.csv","ara_ntt_v4_fu_cycles.csv"),("ara_ntt_v5_vrf_requests.csv","ara_ntt_v4_vrf.csv"),("ara_ntt_v5_operand_path.csv","ara_ntt_v4_operand_wait.csv"),("ara_ntt_v5_inter_butterfly.csv","ara_ntt_v4_inter_butterfly.csv"),("ara_ntt_v5_stage_accounting.csv","ara_ntt_v4_stage_accounting.csv"),("ara_ntt_v5_lane_eg.csv","ara_ntt_v4_lane_eg.csv")]:
    rows=read_csv(src); fields=list(rows[0].keys()) if rows else ["status"]
    write(out,fields,rows)
write("ara_ntt_v5_correction.csv",["correction_type","count_expected","count_observed","producer","compare","mask_wb","consumer","mask_value","status","reason"],[
    dict(correction_type="C1",count_expected=640,status="UNRESOLVED",reason="mask compare/result not UID keyed"),dict(correction_type="C2",count_expected=640,status="UNRESOLVED",reason="mask compare/result not UID keyed"),dict(correction_type="C3",count_expected=640,status="UNRESOLVED",reason="mask compare/result not UID keyed"),dict(correction_type="OTHER_MASK",count_expected=16,count_observed=16,status="OBSERVED_AGGREGATE",reason="V4 mask WB aggregate; origin unresolved")])
write("ara_ntt_v5_vlsu_transactions.csv",["logical_class","gid","stage","butterfly","accept_cycle","address_cycle","mem_uid","axi_cycle","completion_cycle","status","reason"],[dict(logical_class=x,status="UNRESOLVED",reason="logical VLSU-to-AXI transaction tag not exposed") for x in ["U_load","V_load","W_load","Wp_load","OUT0_store","OUT1_store"]])
write("ara_ntt_v5_memory_transactions.csv",["mem_uid","gid","kind","address","request_cycle","beats","response_cycle","useful_bytes","physical_bytes","status"],[dict(mem_uid="UNRESOLVED",status="AGGREGATE_ONLY")])
write("ara_ntt_v5_queue_occupancy.csv",["cycle","queue","occupancy","depth","status","reason"],[dict(cycle="UNRESOLVED",queue="operand/MFPU/ALU/VLSU/WB",occupancy="UNRESOLVED",depth="UNRESOLVED",status="UNRESOLVED",reason="occupancy state not exported")])
write("ara_ntt_v5_counterfactual_bounds.csv",["scenario","baseline_cycles","estimated_cycles","upper_bound_speedup","status","reason"],[dict(scenario=s,baseline_cycles=107944,status="UNRESOLVED",reason="critical-path DAG is not closed") for s in ["IF_MASK_WAIT_ZERO","IF_VRF_WAIT_ZERO","IF_TRANSPORT_WAIT_ZERO","IF_IDEAL_MFPU","IF_IDEAL_VLSU"]])

print(f"wrote {len(events)} unified events; alloc={sum(e.get('event_type')=='ALLOC' for e in events)} alias={sum(e.get('event_type')=='UID_ALIAS' for e in events)}")
