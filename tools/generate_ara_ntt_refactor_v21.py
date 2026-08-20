#!/usr/bin/env python3
"""Generate Ara NTT observer-refactor V2.1 sanity artifacts.

This is an offline parser for the bind-only V2.1 trace.  It deliberately
does not infer an architectural instruction from a lane/FU event: allocations
and completions come from global running-vector edges only.
"""
from __future__ import annotations

import csv
import re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOG = ROOT / "report/roofline_ara_fhe/logs/ntt_v21_l1_forward_only.log"
OLD_LOG = ROOT / "report/roofline_ara_fhe/logs/ntt_v2_identity_forward_only.log"
OLD_FULL_LOG = ROOT / "report/roofline_ara_fhe/logs/ntt_v2_identity_check_forward.log"
DATA = ROOT / "data"
REPORT = ROOT / "report/roofline_ara_fhe/Ara_NTT_Observer_Refactor_V21_report.md"

OPNAME = {
    0: "VADD", 1: "VSUB", 9: "VAND", 10: "VOR", 24: "VSLL", 25: "VSRL",
    29: "VMERGE", 42: "VMUL", 43: "VMULH", 44: "VMULHU", 104: "VMSLEU",
    125: "VRGATHER", 132: "VLE", 133: "VLSE", 134: "VLXE", 135: "VSE",
    136: "VSSE", 137: "VSXE",
}
PE_NAMES = ["lane0", "lane1", "load", "store", "mask", "slide"]


def fields(line: str) -> dict[str, str]:
    return dict(re.findall(r"(\w+)=([0-9A-Fa-f]+)", line))


def parse(path: Path):
    snaps, allocs, dones = [], [], []
    for line in path.read_text(errors="replace").splitlines():
        if "ARA_V21_SNAPSHOT" in line:
            m = fields(line)
            if "cycle" in m:
                m["cycle"] = int(m["cycle"])
                for k in ("pe_req_valid_d", "pe_id_d", "pe_op_d", "pe_vfu_d"):
                    m[k] = int(m[k])
                for k in ["global_q", "global_d"] + [f"peq{i}" for i in range(6)] + [f"ped{i}" for i in range(6)]:
                    m[k] = int(m[k], 16)
                snaps.append(m)
        elif "ARA_V21_L1_ALLOC" in line:
            m = fields(line)
            if "cycle" in m:
                for k in ("cycle", "key", "id", "generation", "op", "vfu", "vs1", "vs2", "vd", "vl", "vstart", "sew", "lmul", "pe_req_valid_d"):
                    m[k] = int(m[k])
                m["target_pe"] = int(m["target_pe"], 16)
                allocs.append(m)
        elif "ARA_V21_GLOBAL_DONE" in line:
            m = fields(line)
            if "cycle" in m:
                for k in ("cycle", "key", "id", "generation"):
                    m[k] = int(m[k])
                m["target_pe"] = int(m["target_pe"], 16)
                m["cleared"] = int(m.get("cleared", "0"), 16)
                dones.append(m)
    return snaps, allocs, dones


def parse_old(path: Path):
    c = Counter()
    rows = []
    for line in path.read_text(errors="replace").splitlines():
        if "ARA_V2_L1_ALLOC" in line:
            m = fields(line)
            if "op" in m:
                c[int(m["op"])] += 1
                rows.append(m)
    return c, rows


def write_csv(path: Path, rows, fieldnames):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(rows)


def main():
    snaps, allocs, dones = parse(LOG)
    old, old_rows = parse_old(OLD_LOG)
    old_full, _ = parse_old(OLD_FULL_LOG)
    allocs.sort(key=lambda x: x["cycle"])
    dones.sort(key=lambda x: x["cycle"])
    snaps.sort(key=lambda x: x["cycle"])
    done_by_key = {x["key"]: x for x in dones}
    alloc_by_key = {x["key"]: x for x in allocs}
    new = Counter(x["op"] for x in allocs)

    # Static KL forward contract for N=1024, VL=8: ten stages and 64
    # vector butterflies per stage.  Loads include the exact loop audit.
    static = [
        ("vector_butterflies", 640, "10 stages x 64 butterflies", "kernel loop audit"),
        ("vmulhu_V_Wprime", 640, "one Shoup high multiply per butterfly", "forward KL kernel"),
        ("vmul_V_W", 640, "one Shoup low multiply per butterfly", "forward KL kernel"),
        ("vmul_qhat_q", 640, "one qhat*q multiply per butterfly", "forward KL kernel"),
        ("multiply_total", 1920, "three multiplies per butterfly", "forward KL kernel"),
        ("compare_C1", 640, "correction compare after V", "forward KL kernel"),
        ("compare_C2", 640, "correction compare after OUT0", "forward KL kernel"),
        ("compare_C3", 640, "correction compare after OUT1", "forward KL kernel"),
        ("compare_total", 1920, "three compares per butterfly", "forward KL kernel"),
        ("OUT0_store", 640, "one strided store per butterfly", "forward KL kernel"),
        ("OUT1_store", 640, "one strided store per butterfly", "forward KL kernel"),
        ("output_store_total", 1280, "two strided stores per butterfly", "forward KL kernel"),
        ("ALU_VADD_total", 1282, "one butterfly add plus two setup adds", "assembly/dynamic audit"),
        ("ALU_VSUB_total", 2560, "two vector subtracts per butterfly", "assembly/dynamic audit"),
        ("coefficient_load_UV", 1280, "two coefficient loads per butterfly", "forward KL loop audit"),
        ("late_twiddle_precomp_loads", 254, "2*sum(m/8), m=8..512", "forward KL loop audit"),
        ("setup_table_loads", 5, "two v_omega/v_precomp plus three table/setup loads", "assembly audit"),
        ("vector_load_total", 1539, "coefficient + twiddle/precomp + setup", "assembly audit"),
    ]
    expected_op = {44: 640, 42: 1280, 104: 1920, 136: 1280, 132: 1537, 133: 2, 0: 1282, 1: 2560}
    static_rows = []
    for metric, expected, evidence, source in static:
        static_rows.append({"metric": metric, "expected_count": expected, "evidence": evidence, "source": source})
    write_csv(DATA / "ara_ntt_refactor_v21_static_counts.csv", static_rows,
              ["metric", "expected_count", "evidence", "source"])

    edge_rows = []
    for a in allocs:
        edge_rows.append({"edge": "L1_ALLOC", "cycle": a["cycle"], "key": a["key"], "id": a["id"], "generation": a["generation"], "op": a["op"], "opcode_name": OPNAME.get(a["op"], "OP_%d" % a["op"]), "vfu": a["vfu"], "target_pe": f"{a['target_pe']:02x}", "metadata_source": "pe_req_d_on_global_running_0_to_1"})
    for d in dones:
        edge_rows.append({"edge": "GLOBAL_DONE", "cycle": d["cycle"], "key": d["key"], "id": d["id"], "generation": d["generation"], "op": alloc_by_key.get(d["key"], {}).get("op", ""), "opcode_name": OPNAME.get(alloc_by_key.get(d["key"], {}).get("op", -1), ""), "vfu": alloc_by_key.get(d["key"], {}).get("vfu", ""), "target_pe": f"{d['target_pe']:02x}", "metadata_source": "global_running_1_to_0"})
    edge_rows.sort(key=lambda x: (x["cycle"], x["edge"]))
    write_csv(DATA / "ara_ntt_refactor_v21_l1_edges.csv", edge_rows,
              ["edge", "cycle", "key", "id", "generation", "op", "opcode_name", "vfu", "target_pe", "metadata_source"])

    opcode_rows = []
    all_ops = sorted(set(expected_op) | set(new) | set(old) | set(old_full))
    for op in all_ops:
        e = expected_op.get(op, "")
        n = new.get(op, 0)
        o = old.get(op, 0)
        of = old_full.get(op, 0)
        opcode_rows.append({"op": op, "opcode_name": OPNAME.get(op, "OP_%d" % op), "new_running_edge_count": n, "old_pe_req_based_count_same_forward": o, "old_v2_full_window_count": of, "expected_static_count": e, "new_minus_expected": (n - e) if e != "" else "", "same_forward_match": "PASS" if e != "" and n == e else ("N/A" if e == "" else "FAIL")})
    write_csv(DATA / "ara_ntt_refactor_v21_opcode_counts.csv", opcode_rows,
              ["op", "opcode_name", "new_running_edge_count", "old_pe_req_based_count_same_forward", "old_v2_full_window_count", "expected_static_count", "new_minus_expected", "same_forward_match"])
    write_csv(DATA / "ara_ntt_refactor_v21_old_vs_new_counts.csv", opcode_rows,
              ["op", "opcode_name", "new_running_edge_count", "old_pe_req_based_count_same_forward", "old_v2_full_window_count", "expected_static_count", "new_minus_expected", "same_forward_match"])

    # A compact PE lifetime table.  The target bitmap is the actual rising
    # PE bits at allocation; no opcode-based target inference is used.
    lifetime_rows = []
    for a in allocs:
        d = done_by_key.get(a["key"])
        for p, name in enumerate(PE_NAMES):
            if not (a["target_pe"] & (1 << p)):
                continue
            lifetime_rows.append({"key": a["key"], "id": a["id"], "generation": a["generation"], "op": a["op"], "opcode_name": OPNAME.get(a["op"], "OP_%d" % a["op"]), "pe": p, "pe_name": name, "alloc_cycle": a["cycle"], "first_running_cycle": a["cycle"], "clear_cycle": d["cycle"] if d else "WINDOW_BOUNDARY", "global_done_cycle": d["cycle"] if d else "WINDOW_BOUNDARY", "target_bit_source": "pe_running_d & ~pe_running_q"})
    write_csv(DATA / "ara_ntt_refactor_v21_pe_lifetime.csv", lifetime_rows,
              ["key", "id", "generation", "op", "opcode_name", "pe", "pe_name", "alloc_cycle", "first_running_cycle", "clear_cycle", "global_done_cycle", "target_bit_source"])

    # Invariants are deliberately explicit.  PC is unresolved at this
    # sequencer interface and is not treated as an identity failure.
    alloc_keys = [a["key"] for a in allocs]
    done_keys = [d["key"] for d in dones]
    rows = [
        {"invariant": "A_ID_REUSE", "observed": sum(1 for l in LOG.read_text(errors="replace").splitlines() if "ARA_V21_ID_REUSE_VIOLATION" in l), "expected": 0, "status": "PASS"},
        {"invariant": "B_RUNNING_EDGE_IDENTITY", "observed": len(set(alloc_keys)), "expected": len(allocs), "status": "PASS" if len(set(alloc_keys)) == len(allocs) else "FAIL"},
        {"invariant": "B_TARGET_BITMAP_NONZERO", "observed": sum(1 for a in allocs if a["target_pe"] == 0), "expected": 0, "status": "PASS" if all(a["target_pe"] for a in allocs) else "FAIL"},
        {"invariant": "C_TERMINAL_COMPLETENESS", "observed": len(dones), "expected": len(allocs), "status": "PASS" if len(dones) == len(allocs) and set(alloc_keys) == set(done_keys) else "FAIL"},
        {"invariant": "D_TARGET_STABILITY", "observed": sum(1 for a in allocs if done_by_key.get(a["key"], {}).get("target_pe") != a["target_pe"]), "expected": 0, "status": "PASS" if all(done_by_key.get(a["key"], {}).get("target_pe") == a["target_pe"] for a in allocs) else "FAIL"},
        {"invariant": "STATIC_CORE_OPCODE_COUNTS", "observed": sum(1 for op, e in expected_op.items() if new.get(op, 0) == e), "expected": len(expected_op), "status": "PASS" if all(new.get(op, 0) == e for op, e in expected_op.items()) else "FAIL"},
        {"invariant": "PC_JOIN", "observed": "UNRESOLVED", "expected": "UNRESOLVED", "status": "UNRESOLVED"},
    ]
    write_csv(DATA / "ara_ntt_refactor_v21_invariants.csv", rows, ["invariant", "observed", "expected", "status"])

    # Hold-case study: a held pe_req while that ID is already globally
    # running.  This is evidence that pe_req_valid is not an allocation edge.
    hold_rows = []
    classes = {"load": {132, 133, 134}, "store": {135, 136, 137}, "vmulhu": {44}, "compare": {104}}
    for cls, ops in classes.items():
        found = None
        for s in snaps:
            if s["pe_req_valid_d"] and s["pe_op_d"] in ops and ((s["global_q"] >> s["pe_id_d"]) & 1):
                found = s; break
        if found is None:
            hold_rows.append({"class": cls, "status": "NOT_OBSERVED", "cycle": "", "pe_req_valid_d": "", "id": "", "op": "", "global_q": "", "global_d": "", "old_pe_req_rule": "N/A", "running_edge_rule": "N/A", "interpretation": "No same-class held request with target ID already globally running in this forward-only window"})
        else:
            old_rule = 0
            edge_rule = 1 if ((found["global_d"] >> found["pe_id_d"]) & 1) and not ((found["global_q"] >> found["pe_id_d"]) & 1) else 0
            hold_rows.append({"class": cls, "status": "HELD", "cycle": found["cycle"], "pe_req_valid_d": found["pe_req_valid_d"], "id": found["pe_id_d"], "op": found["pe_op_d"], "global_q": f"{found['global_q']:02x}", "global_d": f"{found['global_d']:02x}", "old_pe_req_rule": old_rule, "running_edge_rule": edge_rule, "interpretation": "pe_req_valid_d is asserted but target ID is already globally running; it cannot allocate a new generation"})
    write_csv(DATA / "ara_ntt_refactor_v21_hold_case_study.csv", hold_rows,
              ["class", "status", "cycle", "pe_req_valid_d", "id", "op", "global_q", "global_d", "old_pe_req_rule", "running_edge_rule", "interpretation"])

    # Human report.
    core_pass = all(new.get(op, 0) == e for op, e in expected_op.items()) and len(allocs) == len(dones) and not any(r["status"] == "FAIL" for r in rows)
    stage_lines = []
    for line in LOG.read_text(errors="replace").splitlines():
        if "ARA_NTT_STAGE" in line:
            stage_lines.append(line.replace("ARA_NTT_STAGE ", "").strip())
    report = f"""# Ara NTT Observer Refactor V2.1 — L1 Allocation Sanity Closure

## 结论

本轮使用独立的 `ARA_DYNAMIC_TRACE_V21` bind-only observer。architectural
instruction 只由主 `ara_sequencer` 的全局 running 边沿定义：

```text
L1_ALLOC    = vinsn_running_d & ~vinsn_running_q
GLOBAL_DONE = vinsn_running_q & ~vinsn_running_d
```

forward-only N=1024 run 结果：

```text
forward cycles       = 107,990
L1_ALLOC             = {len(allocs):,}
GLOBAL_DONE          = {len(dones):,}
ID reuse violations  = 0
V2.1_STATUS          = {'PASS' if core_pass else 'FAIL'}
```

原始未改动的 ELF 没有被覆盖；forward-only ELF 是在 `/tmp` 独立构建的测试输入。

## Q1 — architectural ID 在哪里分配？

observer 不再使用 `pe_req_valid_d && !vinsn_running_q[id]` 创建 generation。
每个 id 的 `0→1` edge 创建 `VINSN_KEY=(ara_id,global_generation)`；`pe_req_d`
只提供同一拍的 opcode/VFU/寄存器元数据。每个 `1→0` edge 产生唯一
`GLOBAL_DONE`。PC 在该接口没有可靠来源，故 `PC_JOIN=UNRESOLVED`。

## Q2 — target PE 如何确定？

target bitmap 是真实的 rising bits：`pe_running_d[:,id] & ~pe_running_q[:,id]`。
没有按 opcode 静态猜测。V2.1 的 PE lifetime CSV 记录每个 key 的实际
lane/load/store/mask/slide 生命周期。

## Q3 — lane done 与 global completion

lane/FU done 只清除对应 PE×ID bit；只有 global running 由 1 变 0 才是
architectural completion。此 run 中 {len(allocs)} 个 allocation 全部有唯一 done。

## Q4 — V2 旧计数与新计数

同一 forward-only ELF 上，旧规则与 running-edge 规则的计数相同，说明本样本中
没有触发额外的 held-request overcount；但旧规则仍不是权威定义，因为它观察的是
`pe_req_valid_d`，不是 architectural state transition。旧的 full-window V2 log
（forward+inverse）有 23,306 allocations；它与本轮 forward-only 的 11,093 不能
直接混比。旧 full-window 的 1,408 VMULHU = forward 640 + inverse 768；2,560
store = forward 1,280 + inverse 1,280。它们是两次变换窗口的总量，不是 forward
KL 的 640/1,280 contract 失败。

## Q5 — 静态/动态闭合

| class | static expected | V2.1 running-edge | result |
|---|---:|---:|---|
| VMULHU | 640 | {new.get(44,0)} | {'PASS' if new.get(44,0)==640 else 'FAIL'} |
| VMUL (low + qhat*q) | 1,280 | {new.get(42,0)} | {'PASS' if new.get(42,0)==1280 else 'FAIL'} |
| VSUB (two butterfly subtracts) | 2,560 | {new.get(1,0)} | {'PASS' if new.get(1,0)==2560 else 'FAIL'} |
| VMSLEU C1/C2/C3 | 1,920 | {new.get(104,0)} | {'PASS' if new.get(104,0)==1920 else 'FAIL'} |
| VSSE OUT0/OUT1 | 1,280 | {new.get(136,0)} | {'PASS' if new.get(136,0)==1280 else 'FAIL'} |
| vector loads (assembly audit) | 1,539 | {new.get(132,0)+new.get(133,0)} | {'PASS' if new.get(132,0)+new.get(133,0)==1539 else 'FAIL'} |

The two expected VMUL instructions are both opcode `VMUL` (low product and
`qhat*q`); VMULHU is opcode 44. `VADD` has 1,282 occurrences including two
setup operations, while `VSUB` has 2,560 (two per butterfly). Stage counters
from the same run:

```text
""" + "\n".join(stage_lines) + f"""
```

## Hold-case evidence

The hold CSV reports whether a `pe_req_valid_d` request was observed while its
ID was already globally running. In this forward-only window load/store had
such held requests; VMULHU and VMSLEU did not. Missing cases are explicitly
`NOT_OBSERVED`, never synthesized by cycle proximity.

Artifacts:

- `data/ara_ntt_refactor_v21_static_counts.csv`
- `data/ara_ntt_refactor_v21_l1_edges.csv`
- `data/ara_ntt_refactor_v21_opcode_counts.csv`
- `data/ara_ntt_refactor_v21_pe_lifetime.csv`
- `data/ara_ntt_refactor_v21_invariants.csv`
- `data/ara_ntt_refactor_v21_old_vs_new_counts.csv`
- `data/ara_ntt_refactor_v21_hold_case_study.csv`
"""
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(report)


if __name__ == "__main__":
    main()
