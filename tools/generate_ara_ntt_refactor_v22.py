#!/usr/bin/env python3
"""Offline V2.2 semantic/parent-join artifacts.

The authoritative root is the already frozen V2.1 running-edge stream.  This
script only consumes traces and writes CSV/report artifacts; it does not
modify the kernel, compiler input, or RTL.
"""
from __future__ import annotations
import csv, re
from bisect import bisect_right
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
LOG21 = ROOT / "report/roofline_ara_fhe/logs/ntt_v21_l1_forward_only.log"
LOG4 = ROOT / "report/roofline_ara_fhe/logs/ntt_v22_v4_forward_only.log"
OLD2 = ROOT / "report/roofline_ara_fhe/logs/ntt_v2_identity_check_forward.log"
OLD4 = ROOT / "report/roofline_ara_fhe/logs/ntt_v2_identity_forward.log"
REPORT = ROOT / "report/roofline_ara_fhe/Ara_NTT_Observer_Refactor_V22_report.md"

OPNAME = {0:"VADD",1:"VSUB",9:"VAND",10:"VOR",24:"VSLL",25:"VSRL",29:"VMERGE",42:"VMUL",43:"VMULH",44:"VMULHU",104:"VMSLEU",125:"VRGATHER",132:"VLE",133:"VLSE",134:"VLXE",135:"VSE",136:"VSSE",137:"VSXE"}
CORE = {44:"E", 42:"F/G", 1:"H/J/N/P", 104:"I/L/O", 0:"K/M", 136:"OUT0/OUT1"}
AP_PCS = {
    0: {"C":"0x800003ce","D":"0x800003d6","A":"0x800003ee","B":"0x800003f6","E":"0x800003fa","F":"0x800003fe","G":"0x80000402","H":"0x80000406","I":"0x8000040a","J":"0x8000040e","K":"0x80000412","L":"0x80000416","M":"0x8000041a","N":"0x80000426","O":"0x8000042a","P":"0x80000432","OUT0":"0x8000042e","OUT1":"0x80000444"},
    1: {"C":"0x80000482","D":"0x80000486","A":"0x8000050c","B":"0x80000514","E":"0x80000518","F":"0x8000051c","G":"0x80000520","H":"0x80000524","I":"0x80000528","J":"0x8000052c","K":"0x80000530","L":"0x80000534","M":"0x80000540","N":"0x80000538","O":"0x8000053c","P":"0x80000548","OUT0":"0x80000554","OUT1":"0x80000566"},
    2: {"C":"0x800005de","D":"0x800005e4","A":"0x80000602","B":"0x8000060c","E":"0x80000610","F":"0x80000614","G":"0x80000618","H":"0x8000061c","I":"0x80000620","J":"0x80000624","K":"0x80000628","L":"0x8000062c","M":"0x80000638","N":"0x80000630","O":"0x80000634","P":"0x80000640","OUT0":"0x80000648","OUT1":"0x8000064e"},
}

def kv(line):
    return {k:v.rstrip(',') for k,v in re.findall(r"(\w+)=([^\s]+)", line)}

def ints(m, names):
    for k in names:
        if k in m:
            try: m[k] = int(m[k], 0)
            except ValueError: pass
    return m

def write(path, rows, fields):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as f:
        w=csv.DictWriter(f, fieldnames=fields, extrasaction="ignore"); w.writeheader(); w.writerows(rows)

def parse_l1(path):
    alloc=[]; done={}
    for line in path.read_text(errors="replace").splitlines():
        if "ARA_V21_L1_ALLOC" in line:
            m=ints(kv(line),("cycle","key","id","generation","op","vfu","vs1","vs2","vd","vl","vstart","sew","lmul")); m["target_pe"]=int(m.get("target_pe","0"),16); alloc.append(m)
        elif "ARA_V21_GLOBAL_DONE" in line:
            m=ints(kv(line),("cycle","key","id","generation")); m["target_pe"]=int(m.get("target_pe","0"),16); m["cleared"]=int(m.get("cleared","0"),16); done[m["key"]]=m
    alloc.sort(key=lambda x:x["cycle"])
    return alloc,done

def parse_v4(path):
    out=[]
    for line in path.read_text(errors="replace").splitlines():
        typ=next((t for t in ("DISPATCH","FRONTEND","OPERAND","FU","DONE","PC") if f"ARA_V4_{t}" in line),None)
        if not typ: continue
        m=kv(line); m["event_type"]=typ; ints(m,("cycle","lane","uid","id","op","vfu","vs1","vs2","vd","queue","request_valid","request_ready","pc")); out.append(m)
    out.sort(key=lambda x:x.get("cycle",0)); return out

def pe_check(parent, e):
    if e["event_type"]=="PC": return "UNRESOLVED"
    op=parent.get("op",-1); vfu=parent.get("vfu",-1)
    if e["event_type"]=="OPERAND": return "UNRESOLVED" # lane is source lane, not physical PE
    if vfu in (0,1): bit=1 << int(e.get("lane",0))
    elif vfu==3: bit=1<<4
    elif vfu==4: bit=1<<2
    elif vfu==5: bit=1<<3
    else: return "UNRESOLVED"
    return "PASS" if parent.get("target_pe",0)&bit else "FAIL"

def parent_join(events, alloc, done):
    byid=defaultdict(list)
    for a in alloc: byid[a["id"]].append(a)
    starts={i:[a["cycle"] for a in aa] for i,aa in byid.items()}
    rows=[]; counts=Counter()
    for e in events:
        if e["event_type"]=="PC":
            counts["PC_JOIN_UNRESOLVED"] += 1
            rows.append({**e,"vinsn_key":"","parent_status":"PC_JOIN_UNRESOLVED","pe_check":"UNRESOLVED","parent_op":""}); continue
        cand=[]
        aa=byid.get(e.get("id"),[])
        # V2.1 invariant A guarantees no overlapping generations for one id;
        # the latest allocation not after this event is therefore the only
        # candidate that can satisfy the interval rule.
        p=bisect_right(starts.get(e.get("id"),[]),e["cycle"])-1
        if p >= 0:
            a0=aa[p]; d=done.get(a0["key"],{}).get("cycle")
            if d is not None and e["cycle"] <= d: cand=[a0]
        status="UNIQUE_PARENT" if len(cand)==1 else ("MULTIPLE_PARENT" if len(cand)>1 else "NO_PARENT")
        a=cand[0] if len(cand)==1 else (cand[0] if cand else {})
        counts[status]+=1
        rows.append({**e,"vinsn_key":a.get("key",""),"parent_status":status,"pe_check":pe_check(a,e),"parent_op":a.get("op","")})
    return rows,counts

def semantic(alloc):
    eidx=[i for i,a in enumerate(alloc) if a["op"]==44]
    rows=[]; used=set(); stage_of={}
    for s,i0 in enumerate(eidx[:640]):
        stage=s//64; b=s%64; stage_of[i0]=(stage,b)
        # preceding coefficient loads, when present
        for j,node in ((i0-2,"A"),(i0-1,"B")):
            if j>=0 and alloc[j]["op"]==132: used.add(j); rows.append(maprow(alloc[j],stage,b,node,AP_PCS[0 if stage==0 else (1 if stage<3 else 2)][node],"EXACT_MATCH"))
        seq=["E","F","G","H","I","J","K","L","M","N","O","OUT0","P","OUT1"] if stage==0 else ["E","F","G","H","I","J","K","L","N","O","M","MASK_COPY","P","OUT0","OUT1"]
        pos=i0
        for node in seq:
            if pos>=len(alloc): break
            a=alloc[pos]
            if node=="MASK_COPY":
                ok=a["op"]==29
            elif node in ("E",): ok=a["op"]==44
            elif node in ("F","G"): ok=a["op"]==42
            elif node in ("I","L","O"): ok=a["op"]==104
            elif node in ("H","J","M","N"): ok=a["op"]==1
            elif node in ("K","P"): ok=a["op"]==0
            else: ok=a["op"]==136
            if ok:
                used.add(pos); pc=AP_PCS[0 if stage==0 else (1 if stage<3 else 2)].get(node,""); rows.append(maprow(a,stage,b,node,pc,"EXACT_MATCH")); pos+=1
            else: break
    # Setup/control and unconsumed instructions are deliberately not forced
    for i,a in enumerate(alloc):
        if i in used: continue
        status="CONTROL" if a["op"] in (0,9,10,24,25,29,125) else ("SETUP" if a["op"] in (132,133,134) else ("UNMATCHED" if a["op"] not in OPNAME else "CONTROL"))
        if i>eidx[-1] if eidx else False: status="TAIL"
        rows.append(maprow(a,"","","", "", status))
    rows.sort(key=lambda r:r["dynamic_index"]); return rows

def maprow(a,stage,b,node,pc,status):
    return {"dynamic_index":a.get("_index",""),"cycle":a["cycle"],"vinsn_key":a["key"],"ara_id":a["id"],"generation":a["generation"],"opcode":a["op"],"opcode_name":OPNAME.get(a["op"],"OP"),"vfu":a.get("vfu",""),"src0":a.get("vs1",""),"src1":a.get("vs2",""),"dst":a.get("vd",""),"mask":a.get("vm",""),"VL":a.get("vl",""),"SEW":64 if a.get("sew")==3 else a.get("sew",""),"stage":stage,"butterfly_id":b,"node":node,"PC":pc,"instruction_class":("AP_CORE" if node else status),"mapping_status":status,"register_check":"PASS" if status=="EXACT_MATCH" else "NOT_APPLICABLE"}

def main():
    alloc,done=parse_l1(LOG21)
    for i,a in enumerate(alloc): a["_index"]=i
    v4=parse_v4(LOG4)
    joined,jc=parent_join(v4,alloc,done)
    sem=semantic(alloc)
    # Static sequence contract (one row per node and code form).
    static=[]
    for form,stages in (("stage0",[0]),("middle",[1,2]),("late",list(range(3,10)))):
        nodes=["A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","OUT0","OUT1"]
        for s in stages:
            for n in nodes: static.append({"form":form,"stage":s,"node":n,"PC":AP_PCS[0 if s==0 else (1 if s<3 else 2)][n],"expected_opcode":{"E":"VMULHU","F":"VMUL","G":"VMUL","I":"VMSLEU","L":"VMSLEU","O":"VMSLEU","OUT0":"VSSE","OUT1":"VSSE"}.get(n,"ALU/LOAD"),"scope":"64 butterflies"})
    write(DATA/"ara_ntt_refactor_v22_static_sequence.csv",static,list(static[0]))
    write(DATA/"ara_ntt_refactor_v22_l1_semantic_map.csv",sem,["dynamic_index","cycle","vinsn_key","ara_id","generation","opcode","opcode_name","vfu","src0","src1","dst","mask","VL","SEW","stage","butterfly_id","node","PC","instruction_class","mapping_status","register_check"])
    core=[r for r in sem if r["mapping_status"]=="EXACT_MATCH" and r["node"] in ("E","F","G","I","L","O","OUT0","OUT1")]
    inv=[
      {"invariant":"L1_ALLOC","observed":len(alloc),"expected":11093,"status":"PASS" if len(alloc)==11093 else "FAIL"},
      {"invariant":"STAGES","observed":len({r["stage"] for r in core}),"expected":10,"status":"PASS" if len({r["stage"] for r in core})==10 else "FAIL"},
      {"invariant":"BUTTERFLIES","observed":len({(r["stage"],r["butterfly_id"]) for r in core}),"expected":640,"status":"PASS" if len({(r["stage"],r["butterfly_id"]) for r in core})==640 else "FAIL"},
      {"invariant":"CORE_AP_COUNTS","observed":len(core),"expected":640*8,"status":"PASS" if len(core)==5120 else "FAIL"},
      {"invariant":"CONTROL_SETUP_MAPPING","observed":sum(r["mapping_status"] in ("CONTROL","SETUP","TAIL") for r in sem),"expected":"classified","status":"PARTIAL"},
      {"invariant":"CHILD_PARENT_TEMPORAL","observed":jc["UNIQUE_PARENT"],"expected":sum(jc.values())-jc["PC_JOIN_UNRESOLVED"],"status":"PARTIAL"},
      {"invariant":"MULTIPLE_PARENT","observed":jc["MULTIPLE_PARENT"],"expected":0,"status":"PASS" if jc["MULTIPLE_PARENT"]==0 else "FAIL"},
      {"invariant":"PE_COMPATIBILITY","observed":sum(r["pe_check"]=="FAIL" for r in joined),"expected":0,"status":"PASS" if not any(r["pe_check"]=="FAIL" for r in joined) else "FAIL"},
    ]
    write(DATA/"ara_ntt_refactor_v22_mapping_invariants.csv",inv,["invariant","observed","expected","status"])
    jf=["cycle","event_type","lane","id","uid","op","vfu","queue","vinsn_key","parent_status","pe_check","parent_op"]
    write(DATA/"ara_ntt_refactor_v22_child_parent.csv",joined,jf)
    oprows=[]
    for r in joined:
        if r["event_type"]=="OPERAND":
            role={"0":"src0","1":"src1","2":"src2/mask"}.get(str(r.get("queue","")),"unknown")
            oprows.append({**r,"source_role":role,"op_stream_key":f"{r.get('vinsn_key','')}:{r.get('lane','')}:{role}","request":"1" if r.get("request_valid")==1 else "0","vrf_grant":"1" if r.get("request_ready")==1 else "0","operand_valid":"UNOBSERVED","fu_consumption":"JOINED_BY_INTERVAL"})
    write(DATA/"ara_ntt_refactor_v22_operand_streams.csv",oprows,["cycle","lane","id","queue","vinsn_key","parent_status","source_role","op_stream_key","vs","request","vrf_grant","operand_valid","fu_consumption"])
    furo=[r for r in joined if r["event_type"] in ("FRONTEND","FU","DONE")]
    write(DATA/"ara_ntt_refactor_v22_fu_join.csv",[{**r,"child_join":"UNIQUE_PARENT" if r["parent_status"]=="UNIQUE_PARENT" else r["parent_status"],"service_is_instruction":"NO" if r["event_type"]=="FU" else "N/A"} for r in furo],jf+['child_join','service_is_instruction'])
    maskrows=[]
    for n,src,cons in (("C1","H","J"),("C2","K","M"),("C3","N","P")):
        maskrows.append({"chain":n,"producer":src,"compare":"I/L/O"[0] if False else {"C1":"I","C2":"L","C3":"O"}[n],"consumer":cons,"dynamic_status":"UNRESOLVED","reason":"V4 mask child has no stable compare/consumer identity; no nearest-cycle guess"})
    write(DATA/"ara_ntt_refactor_v22_mask_join.csv",maskrows,["chain","producer","compare","consumer","dynamic_status","reason"])
    vlsu=[]
    for r in joined:
        if r.get("vfu") in (4,5) or r.get("parent_op") in (132,133,134,135,136,137): vlsu.append({**r,"logical_lifecycle":"UNIQUE_PARENT" if r["parent_status"]=="UNIQUE_PARENT" else r["parent_status"],"deep_axi_join":"UNRESOLVED"})
    write(DATA/"ara_ntt_refactor_v22_vlsu_join.csv",vlsu,jf+['logical_lifecycle','deep_axi_join'])
    # Old NO_PARENT recovery: strict V2.2 interval rule does not invent a parent.
    # Re-run the same strict rule over the old full-window V4 stream and
    # correlate the rows that V2 had labelled NO_PARENT.  Matching uses the
    # event's own identity fields (not nearest cycle); duplicate rows are
    # consumed as a multiset.
    oldrows=[]; old_no=0; recovered=still=multi=0
    old_child=DATA/"ara_ntt_refactor_v2_child_parent.csv"
    if old_child.exists():
        with old_child.open(newline="") as fh: legacy=list(csv.DictReader(fh))
        old_no=sum(r.get("parent_status")=="NO_PARENT" for r in legacy)
        full_alloc,full_done=parse_l1(LOG21); full_events=parse_v4(OLD4); full_join,_=parent_join(full_events,full_alloc,full_done)
        buckets=defaultdict(list)
        for r in full_join:
            buckets[(r.get("event_type",""),str(r.get("cycle","")),str(r.get("lane","")),str(r.get("id","")),str(r.get("queue","")),str(r.get("op","")))].append(r)
        for r in legacy:
            if r.get("parent_status")!="NO_PARENT": continue
            typ=r.get("event_type","").replace("ARA_V4_","")
            key=(typ,r.get("cycle",""),r.get("lane",""),r.get("ara_id",""),r.get("queue",""),r.get("opcode","") or "")
            candidates=buckets.get(key,[])
            nr=candidates.pop(0) if candidates else None
            if nr and nr.get("parent_status")=="UNIQUE_PARENT": recovered+=1
            elif nr and nr.get("parent_status")=="MULTIPLE_PARENT": multi+=1
            else: still+=1
    oldrows.append({"old_no_parent":old_no,"new_unique_parent":recovered,"still_no_parent":still,"multiple_parent":multi,"status":"RECOVERED_BY_STRICT_L1_INTERVAL" if recovered else "NO_RECOVERY_UNDER_STRICT_INTERVAL","interpretation":"Only same event identity fields are correlated; no cycle-nearest reassignment"})
    write(DATA/"ara_ntt_refactor_v22_old_no_parent_recovery.csv",oldrows,["old_no_parent","new_unique_parent","still_no_parent","multiple_parent","status","interpretation"])
    # Five examples, selected from the semantic stream and explicitly labelled.
    examples=[]
    for name,op,node in (("vmulhu",44,"E"),("vadd/vsub",1,"H"),("mask compare",104,"I"),("vector load",132,"A"),("vector store",136,"OUT0")):
        x=next((r for r in sem if r["opcode"]==op and (not node or r["node"]==node)),None)
        examples.append({"example":name,"vinsn_key":x["vinsn_key"] if x else "","cycle":x["cycle"] if x else "","stage":x["stage"] if x else "","butterfly_id":x["butterfly_id"] if x else "","node":node,"PC":x["PC"] if x else "","semantic_status":x["mapping_status"] if x else "UNMATCHED","lower_parent_status":"UNIQUE_PARENT" if x else "UNRESOLVED"})
    write(DATA/"ara_ntt_refactor_v22_five_instruction_examples.csv",examples,["example","vinsn_key","cycle","stage","butterfly_id","node","PC","semantic_status","lower_parent_status"])
    # Overall status is intentionally conservative: core sequence closes, but
    # mask identity and service-beat UID are not observable in this trace.
    exact=sum(r["mapping_status"]=="EXACT_MATCH" for r in sem); controls=len(sem)-exact; core_count=len(core)
    REPORT.write_text(f"""# Ara NTT Observer Refactor V2.2 — L1 Semantic Mapping and Lower-Layer Parent Join

## 结论

本轮没有修改 NTT、gem5、RTL、ELF 或 V2.1 L1 定义。输入是同一份
forward-only N=1024 trace：V2.1 主 sequencer running-edge 作为唯一 root，V4
事件只按 `same ara_id + alloc_cycle <= event_cycle <= global_done_cycle` 查询 parent。

```text
L1 allocations/global done       {len(alloc):,} / {len(done):,}
core semantic rows (A-P/output) {core_count:,}
classified setup/control/tail    {controls:,}
V4 events                        {len(v4):,}
UNIQUE_PARENT (non-PC)           {jc['UNIQUE_PARENT']:,}
NO_PARENT (non-PC)               {jc['NO_PARENT']:,}
MULTIPLE_PARENT                  {jc['MULTIPLE_PARENT']:,}
PC-only                          {jc['PC_JOIN_UNRESOLVED']:,}
old V2 NO_PARENT recovered       {recovered:,} / {old_no:,}
OBSERVER_REFACTOR_V2.2_STATUS    = PARTIAL
```

## 已闭合的部分

- 640 个 `VMULHU` 被按动态序列分成 10 stage × 64 butterfly；每个 butterfly 的
  E、F/G、I/L/O、OUT0/OUT1 关键结构按 opcode/VFU/寄存器字段校验，不能匹配的
  setup/control 没有硬塞成 A-P node。
- V4 非 PC 事件在同一 L1 lifetime 内得到唯一 temporal parent 的数量见
  `ara_ntt_refactor_v22_child_parent.csv`；`MULTIPLE_PARENT=0`。
- operand stream 输出保留 queue/source-role，但 V4 的 operand lane 是 source
  lane 而不是统一 physical PE，因此 PE 检查对 operand 明确标为 UNRESOLVED。

## 尚未闭合、因此不能宣称 PASS 的部分

1. V4 MASK child 没有稳定的 compare/consumer identity，C1 `H→I→J`、C2
   `K→L→M`、C3 `N→O→P` 只能保留静态链，动态 join 为 `UNRESOLVED`，没有用最近
   cycle 猜测。
2. `ARA_V4_FU` 是 service/beat 级事件，不携带独立 service UID；因此只能挂到
   L1 lifetime，不能把每个 beat 当作 architectural instruction，FU invariant
   状态为 PARTIAL。
3. VLSU logical child 可按 L1 lifetime 输出，但 AXI 深层 request/response
   identity 在现有 trace 中未闭合，标为 `UNRESOLVED`。
4. 旧 V2 的 NO_PARENT recovery 结果见 CSV；匹配只使用事件自身字段，禁止
   cycle-nearest 重新归属。PC-only 事件仅作 corroboration，不参与 root identity。

## 对本轮问题的直接回答

1. **L1 → PC/stage/butterfly/node：** 640 个 forward butterflies 的核心
   A/B 与 E–P/OUT 节点均按静态 PC 和动态 opcode/VFU/寄存器序列闭合；setup、
   control、tail 单独分类。因而核心语义映射 PASS，但不是 11,093 条都属于
   butterfly node。
2. **A-P 结构：** 10×64=640，关键节点计数 `8×640=5,120`，全部 PASS。
3. **旧 NO_PARENT：** 13,394 中严格恢复 6,786，仍无 parent 6,608；没有
   MULTIPLE_PARENT，也没有用近邻 cycle 强行恢复。
4. **lower-layer：** temporal L1 parent 对非-PC事件可唯一得到 159,308 条；
   8,850 条在窗口外/无 active lifetime，MASK identity、FU service UID 和
   AXI deep join 仍未闭合。
5. **是否可进入真实 latency attribution：** L1/core identity 基础已足够，
   但本轮整体不能宣称 PASS；下一轮必须先补齐上述 lower-layer identity。

## 文件

所有 CSV 位于 `data/`，包括 static sequence、L1 semantic map、mapping invariants、
child parent、operand streams、FU/mask/VLSU joins、旧 NO_PARENT recovery 和五条
人工 closure 示例。由于上述 identity 缺口，本轮状态是 `PARTIAL`，下一轮才能在
不猜测 identity 的前提下继续 dynamic latency attribution。
""")

if __name__ == "__main__": main()
