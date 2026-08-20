#!/usr/bin/env python3
"""Derive V10 gating operands from the exact V9 direct-RAW trace.

This is deliberately a zero-replay analysis.  A gate is the direct source
whose recorded result-ready cycle equals the maximum result-ready cycle among
the consumer's direct sources.  Ties are retained as JOINT, never broken by
time-nearest or payload matching.
"""
from __future__ import annotations

import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean, median


ROOT = Path(__file__).resolve().parents[3]
DEFAULT_IN = ROOT / "archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/data/ara_barrett_dependency_trace_v9.csv"
DEFAULT_OUT = ROOT / "runs/development/roofline/barrett_v10/ara_barrett_gating_operand_v10.csv"
DEFAULT_SUMMARY = ROOT / "runs/development/roofline/barrett_v10/ara_barrett_gating_operand_v10_summary.json"

# RVV source notation follows vd, vs2, vs1.  ``source_index`` below is a
# semantic port index: 0=vs2, 1=vs1, M=predicate mask.  It is not an Ara
# requester-port claim.
EDGE_SOURCE = {
    ("first_high", "first_shift_left"): ("0", "v20", "vs2"),
    ("first_low", "first_shift_right"): ("0", "x", "vs2"),
    ("first_shift_right", "first_or"): ("0", "v21", "vs2"),
    ("first_shift_left", "first_or"): ("1", "v20", "vs1"),
    ("first_or", "recip_high"): ("0", "v21", "vs2"),
    ("first_or", "recip_low"): ("0", "v21", "vs2"),
    ("recip_high", "recip_shift_left"): ("0", "v20", "vs2"),
    ("recip_low", "recip_shift_right"): ("0", "v21", "vs2"),
    ("recip_shift_right", "recip_or"): ("0", "v21", "vs2"),
    ("recip_shift_left", "recip_or"): ("1", "v20", "vs1"),
    ("recip_or", "q_multiply"): ("0", "v21", "vs2"),
    ("first_low", "subtract"): ("0", "x", "vs2"),
    ("q_multiply", "subtract"): ("1", "v21", "vs1"),
    ("subtract", "compare1"): ("1", "x", "vs1"),
    ("subtract", "masked_subtract1"): ("0", "x", "vs2"),
    ("compare1", "masked_subtract1"): ("M", "v0", "mask"),
    ("masked_subtract1", "compare2"): ("1", "x", "vs1"),
    ("masked_subtract1", "masked_subtract2"): ("0", "x", "vs2"),
    ("compare2", "masked_subtract2"): ("M", "v0", "mask"),
}

NODE_OFFSET = {
    "first_high": 0x00, "first_low": 0x04,
    "first_shift_right": 0x08, "first_shift_left": 0x0c,
    "first_or": 0x10, "recip_high": 0x14, "recip_low": 0x18,
    "recip_shift_right": 0x1c, "recip_shift_left": 0x20,
    "recip_or": 0x24, "q_multiply": 0x28, "subtract": 0x2c,
    "compare1": 0x30, "masked_subtract1": 0x34,
    "compare2": 0x38, "masked_subtract2": 0x3c,
}
GROUP_BASE = {"v8": 0x8000016c, "v10": 0x800001b0,
              "v12": 0x800001f8, "v14": 0x80000240}


def stat(values):
    return {"mean": round(mean(values), 6), "median": median(values), "max": max(values)}


def pc_for(group, node):
    return f"0x{GROUP_BASE[group] + NODE_OFFSET[node]:08x}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=Path, default=DEFAULT_IN)
    ap.add_argument("--output", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--summary", type=Path, default=DEFAULT_SUMMARY)
    ap.add_argument("--strict", action="store_true")
    args = ap.parse_args()

    with args.input.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise SystemExit("empty V9 input")
    required = {"lane", "barrett_block", "input_register", "element_group",
                "producer_node", "producer_instruction", "consumer_node",
                "consumer_instruction", "producer_fu_accept_cycle",
                "producer_result_ready_cycle", "consumer_eligible_cycle",
                "consumer_fu_accept_cycle", "identity_method"}
    missing = required - set(rows[0])
    if missing:
        raise SystemExit(f"missing V9 columns: {sorted(missing)}")

    # The V9 block ordinal is global (lanes are emitted in an implementation
    # order).  Build an explicit per-lane ordinal only from static input-group
    # order; it does not participate in producer/consumer identity.
    lane_blocks = defaultdict(list)
    for r in rows:
        b = int(r["barrett_block"])
        if b not in lane_blocks[r["lane"]]:
            lane_blocks[r["lane"]].append(b)
    body_iter = {}
    for lane, blocks in lane_blocks.items():
        for rank, block in enumerate(sorted(blocks)):
            body_iter[(lane, block)] = rank // 4

    grouped = defaultdict(list)
    for r in rows:
        key = (r["lane"], r["barrett_block"], r["input_register"],
               r["element_group"], r["consumer_node"],
               r["consumer_fu_accept_cycle"])
        grouped[key].append(r)

    out_rows = []
    gate_counts = Counter()
    consumer_counts = Counter()
    ready_delay = defaultdict(list)
    gate_exec = defaultdict(list)
    malformed = []
    for key, edges in grouped.items():
        lane, block_s, group, elem, consumer, consumer_accept = key
        expected_eligible = {e["consumer_eligible_cycle"] for e in edges}
        if len(expected_eligible) != 1:
            malformed.append((key, "consumer eligible mismatch"))
            continue
        eligible = int(next(iter(expected_eligible)))
        ready_cycles = [int(e["producer_result_ready_cycle"]) for e in edges]
        if max(ready_cycles) != eligible:
            malformed.append((key, f"max ready {max(ready_cycles)} != eligible {eligible}"))
            continue
        gates = [e for e in edges if int(e["producer_result_ready_cycle"]) == eligible]
        if not gates:
            malformed.append((key, "no gate"))
            continue
        gate_kind = "UNIQUE_GATING" if len(gates) == 1 else "JOINT_GATING"
        gating_descriptor = "+".join(e["producer_node"] for e in gates)
        consumer_counts[consumer] += 1
        ready_delay[consumer].append(int(consumer_accept) - eligible)
        for g in gates:
            gate_counts[(consumer, g["producer_node"])] += 1
            gate_exec[(consumer, g["producer_node"])].append(
                int(g["producer_result_ready_cycle"]) - int(g["producer_fu_accept_cycle"]))
        for e in edges:
            edge = (e["producer_node"], e["consumer_node"])
            if edge not in EDGE_SOURCE:
                malformed.append((key, f"no static source for {edge}"))
                continue
            source_index, symbolic_reg, rvv_source = EDGE_SOURCE[edge]
            real_reg = group if symbolic_reg == "x" else symbolic_reg
            gate_source_index = "+".join(EDGE_SOURCE[(g["producer_node"], g["consumer_node"])][0] for g in gates)
            gate_source_reg = "+".join(
                (group if EDGE_SOURCE[(g["producer_node"], g["consumer_node"])][1] == "x"
                 else EDGE_SOURCE[(g["producer_node"], g["consumer_node"])][1])
                for g in gates)
            gate_pc = "+".join(pc_for(group, g["producer_node"]) for g in gates)
            gate_opcode = "+".join(g["producer_instruction"] for g in gates)
            out_rows.append({
                "benchmark": e["benchmark"], "variant": e["variant"],
                "lane": lane, "barrett_block": block_s,
                "body_iteration": body_iter[(lane, int(block_s))],
                "coefficient_group": group, "element_group": elem,
                "consumer_node": consumer, "consumer_pc": pc_for(group, consumer),
                "consumer_opcode": e["consumer_instruction"],
                "producer_node": e["producer_node"], "producer_pc": pc_for(group, e["producer_node"]),
                "producer_opcode": e["producer_instruction"],
                "source_index": source_index, "source_register": real_reg,
                "rvv_source_operand": rvv_source,
                "producer_accept_cycle": e["producer_fu_accept_cycle"],
                "producer_result_ready_cycle": e["producer_result_ready_cycle"],
                "consumer_all_sources_ready_cycle": eligible,
                "consumer_accept_cycle": consumer_accept,
                "producer_execution_latency": int(e["producer_result_ready_cycle"]) - int(e["producer_fu_accept_cycle"]),
                "dependency_wait": eligible - int(e["producer_result_ready_cycle"]),
                "ready_to_execute_delay": int(consumer_accept) - eligible,
                "is_gating_operand": int(e in gates), "gating_kind": gate_kind,
                "gating_source_index": gate_source_index,
                "gating_source_register": gate_source_reg,
                "gating_producer_node": gating_descriptor,
                "gating_producer_pc": gate_pc,
                "gating_producer_opcode": gate_opcode,
                "gating_ready_cycle": eligible,
                "identity_method": e["identity_method"],
            })

    if args.strict:
        if malformed:
            raise SystemExit(f"malformed consumer groups: {malformed[:3]} ({len(malformed)} total)")
        if len(out_rows) != 77824:
            raise SystemExit(f"expected 77824 direct edges, found {len(out_rows)}")
        if any(r["identity_method"].startswith("EXACT_") is False for r in out_rows):
            raise SystemExit("non-exact identity method")
        if any(r["gating_kind"] != "UNIQUE_GATING" for r in out_rows):
            raise SystemExit("unexpected joint gating; requires manual audit")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = list(out_rows[0])
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader(); w.writerows(out_rows)

    summary = {
        "input": str(args.input),
        "output": str(args.output),
        "direct_edge_rows": len(out_rows),
        "dynamic_consumers": sum(consumer_counts.values()),
        "malformed_consumer_groups": len(malformed),
        "joint_gating_consumers": sum(1 for r in grouped.values()
                                       if len({int(e["producer_result_ready_cycle"]) for e in r}) < len(r)),
        "gating_counts": {f"{p}->{c}": n for (c, p), n in sorted(gate_counts.items())},
        "per_consumer_ready_to_execute": {c: stat(v) for c, v in sorted(ready_delay.items())},
        "per_gating_edge_execution": {f"{p}->{c}": stat(v) for (c, p), v in sorted(gate_exec.items())},
        "steady_body_iterations_per_lane": {lane: len(blocks) // 4 for lane, blocks in lane_blocks.items()},
    }
    with args.summary.open("w") as f:
        json.dump(summary, f, indent=2, sort_keys=True)
        f.write("\n")
    print(json.dumps(summary, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
