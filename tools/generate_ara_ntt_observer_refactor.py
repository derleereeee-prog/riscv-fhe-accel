#!/usr/bin/env python3
"""Build layered-key artifacts from the V5 bind-only observer log.

This intentionally refuses to infer PC/stage/element identity from cycle
proximity.  Missing joins are emitted as UNRESOLVED/PARTIAL rather than being
filled with a guessed UID.
"""
from __future__ import annotations
import csv, re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOG = ROOT / "report/roofline_ara_fhe/logs/ntt_v5_refactor_forward2.log"
LOG_V4 = ROOT / "report/roofline_ara_fhe/logs/ntt_v5_one_shot_forward.log"
OUT = ROOT / "data"
OUT.mkdir(exist_ok=True)

PAIR = re.compile(r"(\w+)=([^ ]+)")
def parse(line):
    m = re.search(r"(ARA_V5_\w+)", line)
    if not m: return None
    d = {k:v for k,v in PAIR.findall(line)}
    d["event_type"] = m.group(1)
    try: d["cycle"] = int(d.get("cycle", "-1"))
    except ValueError: d["cycle"] = -1
    for k in ("lane","id","generation","gid","op","vfu"): 
        if k in d:
            try: d[k] = int(d[k])
            except ValueError: pass
    return d

events = []
for line in LOG.read_text(errors="replace").splitlines():
    d = parse(line)
    if d and d["event_type"] in {"ARA_V5_VINSN_ACCEPT","ARA_V5_ARCH_DUPLICATE","ARA_V5_VFU_ACCEPT","ARA_V5_VINSN_DONE","ARA_V5_DONE_UNMATCHED"}:
        events.append(d)

active = {}
fu_seq = Counter()
rows=[]
for d in events:
    lane, iid = d.get("lane",-1), d.get("id",-1)
    gen = d.get("generation")
    if d["event_type"] == "ARA_V5_VINSN_ACCEPT":
        key=f"{iid}:{gen}"
        active[(lane,iid)] = key
        row = {"cycle":d["cycle"],"event_type":"VINSN_ACCEPT","layer":"L1",
               "vinsn_key":key,"lane":lane,"operand_stream":"","element_seq":"",
               "fu_beat_seq":"","result_seq":"","memory_seq":"","PC":"",
               "stage":"","butterfly":"","node":"","vreg":"","bank":"",
               "queue":"","FU":d.get("vfu",""),"address":"","valid":1,"ready":1,
               "stall_reason":"","status":"CLOSED_AT_VFU_ADMISSION","op":d.get("op","")}
    elif d["event_type"] == "ARA_V5_ARCH_DUPLICATE":
        key=active.get((lane,iid),f"{iid}:{d.get('generation','UNRESOLVED')}")
        row = {"cycle":d["cycle"],"event_type":"VINSN_REUSE_BEFORE_DONE","layer":"L1",
               "vinsn_key":key,"lane":lane,"operand_stream":"","element_seq":"",
               "fu_beat_seq":"","result_seq":"","memory_seq":"","PC":"",
               "stage":"","butterfly":"","node":"","vreg":"","bank":"",
               "queue":"","FU":"","address":"","valid":1,"ready":"",
               "stall_reason":"ID_REUSED_BEFORE_DONE","status":"AMBIGUOUS_L1_REUSE","op":""}
    elif d["event_type"] == "ARA_V5_VFU_ACCEPT":
        key=active.get((lane,iid),f"{iid}:UNRESOLVED")
        fu_seq[(lane,key)] += 1
        row = {"cycle":d["cycle"],"event_type":"FU_SERVICE_ADMISSION","layer":"L5",
               "vinsn_key":key,"lane":lane,"operand_stream":"UNRESOLVED","element_seq":"",
               "fu_beat_seq":fu_seq[(lane,key)],"result_seq":"","memory_seq":"","PC":"",
               "stage":"","butterfly":"","node":"","vreg":"","bank":"",
               "queue":"","FU":d.get("vfu",""),"address":"","valid":1,"ready":1,
               "stall_reason":"","status":"SERVICE_BEAT_VISIBLE_EG_UNRESOLVED","op":d.get("op","")}
    elif d["event_type"] == "ARA_V5_VINSN_DONE":
        key=active.get((lane,iid),f"{iid}:UNRESOLVED")
        row = {"cycle":d["cycle"],"event_type":"VINSN_DONE","layer":"L7",
               "vinsn_key":key,"lane":lane,"operand_stream":"","element_seq":"",
               "fu_beat_seq":"","result_seq":"UNRESOLVED","memory_seq":"","PC":"",
               "stage":"","butterfly":"","node":"","vreg":"","bank":"",
               "queue":"","FU":"","address":"","valid":1,"ready":1,
               "stall_reason":"","status":"RESULT_TERMINAL_ONLY","op":""}
        active.pop((lane,iid),None)
    else:
        key=active.get((lane,iid),f"{iid}:UNRESOLVED")
        row = {"cycle":d["cycle"],"event_type":"DONE_UNMATCHED","layer":"L7",
               "vinsn_key":key,"lane":lane,"operand_stream":"","element_seq":"",
               "fu_beat_seq":"","result_seq":"","memory_seq":"","PC":"",
               "stage":"","butterfly":"","node":"","vreg":"","bank":"",
               "queue":"","FU":"","address":"","valid":1,"ready":"",
               "stall_reason":"NO_ACTIVE_L1_KEY","status":"UNRESOLVED","op":""}
    rows.append(row)

fields=["cycle","event_type","layer","vinsn_key","lane","operand_stream","element_seq","fu_beat_seq","result_seq","memory_seq","PC","stage","butterfly","node","vreg","bank","queue","FU","address","valid","ready","stall_reason","status","op"]
with (OUT/"ara_ntt_observer_refactor_events.csv").open("w",newline="") as f:
    w=csv.DictWriter(f,fieldnames=fields); w.writeheader(); w.writerows(rows)

by=defaultdict(lambda: {"accept":0,"duplicate":0,"done":0,"first":"","last":""})
for r in rows:
    if r["event_type"] not in {"VINSN_ACCEPT","VINSN_REUSE_BEFORE_DONE","VINSN_DONE"}: continue
    k=(r["lane"],r["vinsn_key"])
    x=by[k]; typ=r["event_type"]
    x[{"VINSN_ACCEPT":"accept","VINSN_REUSE_BEFORE_DONE":"duplicate","VINSN_DONE":"done"}[typ]]+=1
    x["first"] = r["cycle"] if not x["first"] else min(int(x["first"]),int(r["cycle"]))
    x["last"] = r["cycle"]
with (OUT/"ara_ntt_observer_refactor_vinsn.csv").open("w",newline="") as f:
    fs=["lane","vinsn_key","accept","duplicate_before_done","done","first_cycle","last_cycle","status"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for (lane,key),x in sorted(by.items()):
        status="AMBIGUOUS_L1_REUSE" if x["duplicate"] else ("CLOSED" if x["done"] else "OPEN")
        w.writerow({"lane":lane,"vinsn_key":key,"accept":x["accept"],"duplicate_before_done":x["duplicate"],"done":x["done"],"first_cycle":x["first"],"last_cycle":x["last"],"status":status})

lane_counts=Counter((r["lane"],r["event_type"]) for r in rows)
with (OUT/"ara_ntt_observer_refactor_key_invariants.csv").open("w",newline="") as f:
    fs=["invariant","lane0_observed","lane1_observed","expected_or_note","status"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for inv,typ,note,status in [
      ("L1 VINSN admission","VINSN_ACCEPT","one per admitted VFU op","OBSERVED"),
      ("L1 same-ID reuse before terminal done","VINSN_REUSE_BEFORE_DONE","must be zero for simple generation lifecycle","AMBIGUOUS_L1_REUSE"),
      ("L1 terminal done","VINSN_DONE","one per completed instruction","OBSERVED"),
      ("L5 FU service beat","FU_SERVICE_ADMISSION","visible admission, EG counter not exposed","PARTIAL"),
      ("L3 operand stream join","","queue/source role not in this run","UNRESOLVED"),
      ("L4 VRF element transaction","","bank/element identity not joined","UNRESOLVED"),
      ("L8 logical memory transaction","","AXI logical-op join not in this run","UNRESOLVED")]:
        if typ:
            vals=[lane_counts[(l,typ)] for l in (0,1)]
        else: vals=["","" ]
        w.writerow({"invariant":inv,"lane0_observed":vals[0],"lane1_observed":vals[1],"expected_or_note":note,"status":status})

with (OUT/"ara_ntt_observer_refactor_five_instruction_closure.csv").open("w",newline="") as f:
    fs=["sample","L1","L2","L3","L4","L5","L6/L7","PC_stage_join","status"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for sample in ("vmulhu","ALU vadd/vsub","MASK compare","vector load","vector store"):
        w.writerow({"sample":sample,"L1":"visible","L2":"visible per lane","L3":"not joined","L4":"not joined","L5":"admission visible","L6/L7":"terminal aggregate only","PC_stage_join":"not available from PE request","status":"PARTIAL_UNRESOLVED"})

with (OUT/"ara_ntt_observer_refactor_coverage.csv").open("w",newline="") as f:
    fs=["layer","key_or_signal","observed","identity_status","reason"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    for row in [
      ("L0","PC/stage/butterfly/node",0,"UNRESOLVED","PE request has no originating PC"),
      ("L1","vfu_operation_valid_d + id",1,"PARTIAL","same ID is reused before observed done"),
      ("L2","lane_id + L1 key",1,"OBSERVED","two lane instances logged separately"),
      ("L3","operand queue/source role",0,"UNRESOLVED","not enabled in this V5 run"),
      ("L4","VRF bank/element sequence",0,"UNRESOLVED","no reliable stream join"),
      ("L5","VFU service admission",1,"PARTIAL","service beat visible; EG counter not exposed"),
      ("L6/L7","WB/result beat",0,"PARTIAL","only terminal done is joined"),
      ("L8","logical memory transaction",0,"UNRESOLVED","AXI beat not joined")]:
        w.writerow(dict(zip(fs,row)))

# A compact stream/FU view is useful to readers while retaining the no-guess rule.
with (OUT/"ara_ntt_observer_refactor_fu_beats.csv").open("w",newline="") as f:
    fs=["lane","vinsn_key","FU","service_beats","status"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    agg=Counter((r["lane"],r["vinsn_key"],r["FU"]) for r in rows if r["event_type"]=="FU_SERVICE_ADMISSION")
    for (lane,key,fu),n in sorted(agg.items()): w.writerow({"lane":lane,"vinsn_key":key,"FU":fu,"service_beats":n,"status":"EG_UNRESOLVED"})

# V4 is intentionally kept as a separate lower-layer stream.  Its dispatch
# signal is the outer broadcast/lane-facing handshake and is not merged into
# L1; this makes the old alias source auditable instead of hiding it.
v4=[]
for line in LOG_V4.read_text(errors="replace").splitlines():
    m=re.search(r"(ARA_V4_\w+)",line)
    if not m: continue
    d={k:v for k,v in PAIR.findall(line)}; typ=m.group(1)
    if typ not in {"ARA_V4_DISPATCH","ARA_V4_FRONTEND","ARA_V4_FU","ARA_V4_OPERAND","ARA_V4_DONE","ARA_V4_PC"}: continue
    v4.append({"cycle":d.get("cycle",""),"event_type":typ,"lane":d.get("lane",""),"id":d.get("id",""),"uid":d.get("uid",""),"queue":d.get("queue",""),"kind":d.get("kind",""),"op":d.get("op",""),"vfu":d.get("vfu","")})
with (OUT/"ara_ntt_observer_refactor_v4_events.csv").open("w",newline="") as f:
    fs=["cycle","event_type","lane","id","uid","queue","kind","op","vfu"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader(); w.writerows(v4)
with (OUT/"ara_ntt_observer_refactor_v4_summary.csv").open("w",newline="") as f:
    fs=["event_type","count","identity_status","note"]
    w=csv.DictWriter(f,fieldnames=fs); w.writeheader()
    c=Counter(x["event_type"] for x in v4)
    for typ,n in sorted(c.items()):
        status="OUTER_HANDSHAKE_NOT_L1" if typ in {"ARA_V4_DISPATCH","ARA_V4_FRONTEND"} else "LOWER_LAYER_PARTIAL"
        note="Do not interpret as new VINSN allocation"
        w.writerow({"event_type":typ,"count":n,"identity_status":status,"note":note})

print(f"events={len(rows)} vinsn_keys={len(by)}")
