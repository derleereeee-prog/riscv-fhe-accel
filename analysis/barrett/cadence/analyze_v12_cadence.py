#!/usr/bin/env python3
"""V12 A--E launch-cadence attribution from the observer-only replay.

The accounting has two deliberately separate dimensions:
  * `USEFUL_FU_SERVICE` is an exact, mutually-exclusive interval partition:
    the previous vector instruction has an actual element-group FU accept in
    that cycle.
  * `next_instruction_gate` describes the (possibly overlapping) state of the
    next instruction.  Thus an MFPU result can still be unavailable while the
    preceding vector instruction is doing useful work; those cycles are not
    falsely added to the launch interval a second time.
"""
from __future__ import annotations

import argparse
import csv
import re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LOG_ON = ROOT / "archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/logs/barrett_v12/monitor_on_clean.log"
LOG_OFF = ROOT / "archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/logs/barrett_v12/monitor_off.log"
OUT_DETAIL = ROOT / "runs/development/roofline/barrett_v12/ara_barrett_v12_ae_cadence.csv"
OUT_CYCLES = ROOT / "runs/development/roofline/barrett_v12/ara_barrett_v12_ae_cycle_trace.csv"
OUT_SUMMARY = ROOT / "runs/development/roofline/barrett_v12/ara_barrett_v12_ae_summary.csv"

KV = re.compile(r"(\w+)=([^\s]+)")
NODES = ("A_first_high", "B_first_low", "C_first_shift_right", "D_first_shift_left", "E_first_or")
NODE_SHORT = dict(zip(NODES, "ABCDE"))
PORTS = {"A_first_high": (2, 3), "B_first_low": (2, 3),
         "C_first_shift_right": (1,), "D_first_shift_left": (1,), "E_first_or": (0, 1)}
FU = {"A_first_high": "MFPU", "B_first_low": "MFPU", "C_first_shift_right": "ALU",
      "D_first_shift_left": "ALU", "E_first_or": "ALU"}
PRODUCERS = {"A_first_high": (), "B_first_low": (), "C_first_shift_right": ("B_first_low",),
             "D_first_shift_left": ("A_first_high",),
             "E_first_or": ("C_first_shift_right", "D_first_shift_left")}
EDGE_NODES = tuple(zip(NODES, NODES[1:]))


def flds(line: str) -> dict[str, str]:
    return dict(KV.findall(line))


def asint(d: dict[str, str], key: str) -> int:
    return int(d[key])


def pct(values: list[int], q: float) -> float:
    if not values:
        return 0.0
    values = sorted(values)
    pos = (len(values) - 1) * q
    lo, hi = int(pos), min(int(pos) + 1, len(values) - 1)
    return values[lo] + (values[hi] - values[lo]) * (pos - lo)


def write_csv(path: Path, rows: list[dict[str, object]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        raise RuntimeError(f"no rows for {path}")
    with path.open("w", newline="") as out:
        w = csv.DictWriter(out, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)


def template(xs: list[dict[str, int]]) -> bool:
    """Exact frozen A--E prefix; v8/v10/v12/v14 provide four groups/body."""
    a = xs[0]
    inp, mul = a["vs2"], a["vs1"]
    want = ((44, 20, mul, inp), (42, inp, mul, inp), (25, 21, 0, inp),
            (24, 20, 0, 20), (10, 21, 20, 21))
    return inp in (8, 10, 12, 14) and mul == inp + 1 and all(
        (x["opcode"], x["vd"], x["vs1"], x["vs2"]) == y for x, y in zip(xs, want))


def event_cycle(table, key, default=None):
    return table.get(key, default)


def main() -> None:
    global LOG_ON, LOG_OFF, OUT_DETAIL, OUT_CYCLES, OUT_SUMMARY
    ap = argparse.ArgumentParser()
    ap.add_argument("--input-root", type=Path, default=ROOT / "archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03")
    ap.add_argument("--output-root", type=Path, default=ROOT / "runs/development/roofline/barrett_v12")
    ap.add_argument("--strict", action="store_true")
    args = ap.parse_args()
    LOG_ON = args.input_root / "logs/barrett_v12/monitor_on_clean.log"
    LOG_OFF = args.input_root / "logs/barrett_v12/monitor_off.log"
    OUT_DETAIL = args.output_root / "ara_barrett_v12_ae_cadence.csv"
    OUT_CYCLES = args.output_root / "ara_barrett_v12_ae_cycle_trace.csv"
    OUT_SUMMARY = args.output_root / "ara_barrett_v12_ae_summary.csv"

    pe_by_lane: dict[int, list[dict[str, int]]] = defaultdict(list)
    req_accept: dict[tuple[int, int, int], int] = {}
    candidate: dict[tuple[int, int, int, int], int] = {}
    grant: dict[tuple[int, int, int, int], int] = {}
    operand_valid: dict[tuple[int, int, int, int], int] = {}
    queue_pop: dict[tuple[int, int, int, int], int] = {}
    state: dict[tuple[int, int], dict[str, int]] = {}
    fu_accept: dict[tuple[int, int, int], int] = {}
    result_ready: dict[tuple[int, int, int], int] = {}
    final_wb: dict[tuple[int, int, int], int] = {}
    scoreboard: dict[tuple[int, int, int], int] = {}
    hw_on = hw_off = None
    success_on = success_off = False
    assertions: list[str] = []

    for line in LOG_ON.open(errors="replace"):
        if "[hw-cycles]" in line:
            hw_on = int(re.search(r"(\d+)", line).group(1))
        if "SUCCESS" in line:
            success_on = True
        if "ARA_V12_ASSERT" in line or "ARA_V8_ASSERT" in line or "ARA_V6B_ASSERT" in line:
            assertions.append(line.strip())
        if not line.startswith("ARA_"):
            continue
        typ, d = line.split()[0], flds(line)
        if typ == "ARA_V12_INSN" and d.get("event") == "pe_accept":
            pe_by_lane[asint(d, "lane")].append({k: asint(d, k) for k in
                ("cycle", "lane", "uid", "native_id", "opcode", "vd", "vs1", "vs2")})
        elif typ == "ARA_V12_STATE":
            state[(asint(d, "lane"), asint(d, "cycle"))] = {
                "alu_ready": asint(d, "alu_ready"), "mfpu_ready": asint(d, "mfpu_vmul_ready"),
                "alu_valid": asint(d, "alu_valid"), "mfpu_valid": asint(d, "mfpu_valid")}
        elif typ == "ARA_V12_REQ":
            lane, uid, port, cyc = asint(d, "lane"), asint(d, "consumer_uid"), asint(d, "port"), asint(d, "cycle")
            e = d.get("event")
            if e == "request_accept":
                req_accept[(lane, uid, port)] = cyc
            elif e in ("vrf_candidate", "vrf_grant", "operand_valid"):
                key = (lane, uid, port, asint(d, "group"))
                {"vrf_candidate": candidate, "vrf_grant": grant, "operand_valid": operand_valid}[e][key] = cyc
        elif typ == "ARA_V12_QUEUE" and d.get("event") == "operand_pop":
            queue_pop[(asint(d, "lane"), asint(d, "consumer_uid"), asint(d, "port"), asint(d, "group"))] = asint(d, "cycle")
        elif typ in ("ARA_V6B_MFPU_ACCEPT", "ARA_V6B_ALU_ACCEPT") and d.get("event") == "fu_accept":
            fu_accept[(asint(d, "lane"), asint(d, "lane_uid"), asint(d, "group"))] = asint(d, "cycle")
        elif typ == "ARA_V6B_MFPU_RESULT" and d.get("event") == "result_ready":
            result_ready[(asint(d, "lane"), asint(d, "lane_uid"), asint(d, "group"))] = asint(d, "cycle")
        elif typ in ("ARA_V6B_MFPU_WB", "ARA_V6B_ALU_WB") and d.get("event") == "writeback_final":
            final_wb[(asint(d, "lane"), asint(d, "lane_uid"), asint(d, "group"))] = asint(d, "cycle")
        elif typ == "ARA_V8_SCORE" and d.get("event") == "scoreboard_ready":
            scoreboard[(asint(d, "lane"), asint(d, "producer_uid"), asint(d, "group"))] = asint(d, "cycle")

    for line in LOG_OFF.open(errors="replace"):
        if "[hw-cycles]" in line:
            hw_off = int(re.search(r"(\d+)", line).group(1))
        if "SUCCESS" in line:
            success_off = True

    blocks: list[dict[str, object]] = []
    for lane, xs in pe_by_lane.items():
        xs.sort(key=lambda x: (x["cycle"], x["uid"]))
        for at in range(len(xs) - 4):
            if template(xs[at:at + 5]):
                blocks.append({"lane": lane, "sequence": at, "input_register": xs[at]["vs2"],
                               "nodes": {node: xs[at + i] for i, node in enumerate(NODES)}})
    by_lane: dict[int, list[dict[str, object]]] = defaultdict(list)
    for block in blocks:
        by_lane[block["lane"]].append(block)
    for lane, bb in by_lane.items():
        bb.sort(key=lambda b: b["nodes"]["A_first_high"]["cycle"])
        for rank, b in enumerate(bb):
            b["barrett_block"] = rank
            b["body_iteration"] = rank // 4
            b["coefficient_group"] = f"v{b['input_register']}"

    # Explicit unique uid-to-static-node map is used everywhere below.
    identities: dict[tuple[int, int], dict[str, object]] = {}
    duplicate_identities = []
    for b in blocks:
        for node, insn in b["nodes"].items():
            key = (b["lane"], insn["uid"])
            if key in identities:
                duplicate_identities.append(key)
            identities[key] = {**b, "node": node, "insn": insn}

    details: list[dict[str, object]] = []
    cycles: list[dict[str, object]] = []
    bad_lifecycle: list[str] = []
    for b in blocks:
        lane = b["lane"]
        for prev_node, next_node in EDGE_NODES:
            prev, nxt = b["nodes"][prev_node], b["nodes"][next_node]
            prev_uid, next_uid = prev["uid"], nxt["uid"]
            p0, n0 = fu_accept.get((lane, prev_uid, 0)), fu_accept.get((lane, next_uid, 0))
            p_groups = [fu_accept.get((lane, prev_uid, g)) for g in range(4)]
            n_groups = [fu_accept.get((lane, next_uid, g)) for g in range(4)]
            ports = PORTS[next_node]
            reqs = [req_accept.get((lane, next_uid, p)) for p in ports]
            cands = [candidate.get((lane, next_uid, p, 0)) for p in ports]
            grants = [grant.get((lane, next_uid, p, 0)) for p in ports]
            valids = [operand_valid.get((lane, next_uid, p, 0)) for p in ports]
            pops = [queue_pop.get((lane, next_uid, p, 0)) for p in ports]
            producer_objs = [b["nodes"][x] for x in PRODUCERS[next_node]]
            prod_result = []
            prod_score = []
            for prod in producer_objs:
                key = (lane, prod["uid"], 0)
                # ALU publishes its result at its observed final writeback;
                # MFPU has an earlier distinct result-ready event.
                prod_result.append(result_ready.get(key, final_wb.get(key)))
                prod_score.append(scoreboard.get(key))
            values = [p0, n0, *p_groups, *n_groups, *reqs, *cands, *grants, *valids, *pops,
                      *prod_result, *prod_score]
            if any(v is None for v in values):
                bad_lifecycle.append(f"lane{lane} block{b['barrett_block']} {prev_node}->{next_node}")
                continue
            interval = n0 - p0
            service_cycles = {c for c in p_groups if p0 <= c < n0}
            stage_counts = Counter()
            gate_counts = Counter()
            target_ready_at_accept = state.get((lane, n0), {}).get("mfpu_ready" if FU[next_node] == "MFPU" else "alu_ready")
            for cyc in range(p0, n0):
                direct_result_ready = all(cyc >= r for r in prod_result)
                direct_score_ready = all(cyc >= r for r in prod_score)
                if not direct_result_ready:
                    gate = "DEPENDENCY_NOT_READY"
                elif not direct_score_ready:
                    gate = "SCOREBOARD_BLOCKED"
                elif not all(cyc >= r for r in reqs):
                    gate = "REQUESTER_NOT_CANDIDATE"
                elif not all(cyc >= r for r in cands):
                    gate = "REQUESTER_NOT_CANDIDATE"
                elif not all(cyc >= r for r in grants):
                    gate = "VRF_NO_GRANT"
                elif not all(cyc >= r for r in valids):
                    gate = "OPERAND_TRANSPORT_WAIT"
                elif not all(cyc >= r for r in pops):
                    gate = "OPERAND_QUEUE_WAIT"
                else:
                    ready_key = "mfpu_ready" if FU[next_node] == "MFPU" else "alu_ready"
                    st = state.get((lane, cyc))
                    gate = "TARGET_FU_NOT_READY" if st and not st[ready_key] else "READY_BUT_NOT_ACCEPTED"
                # Primary accounting is deliberately exclusive.  Useful prior
                # service wins because it is an actual accept event; `gate`
                # preserves any overlapping causal condition for the next op.
                primary = "USEFUL_FU_SERVICE" if cyc in service_cycles else gate
                stage_counts[primary] += 1
                gate_counts[gate] += 1
                cycles.append({"lane": lane, "barrett_block": b["barrett_block"], "body_iteration": b["body_iteration"],
                               "coefficient_group": b["coefficient_group"], "edge": f"{NODE_SHORT[prev_node]}->{NODE_SHORT[next_node]}",
                               "previous_instruction": prev_node, "next_instruction": next_node, "cycle": cyc,
                               "previous_fu_service": int(cyc in service_cycles), "next_instruction_gate": gate,
                               "primary_interval_class": primary,
                               "previous_eg_accept": int(cyc in service_cycles),
                               "target_fu_ready": state.get((lane, cyc), {}).get("mfpu_ready" if FU[next_node] == "MFPU" else "alu_ready", "")})
            if sum(stage_counts.values()) != interval:
                bad_lifecycle.append(f"partition lane{lane} block{b['barrett_block']} {prev_node}->{next_node}")
            detail = {"lane": lane, "barrett_block": b["barrett_block"], "body_iteration": b["body_iteration"],
                      "coefficient_group": b["coefficient_group"], "edge": f"{NODE_SHORT[prev_node]}->{NODE_SHORT[next_node]}",
                      "previous_instruction": prev_node, "next_instruction": next_node,
                      "previous_pe_accept": prev["cycle"], "previous_fu_accept_eg0": p0,
                      "previous_fu_accept_eg1": p_groups[1], "previous_fu_accept_eg2": p_groups[2], "previous_fu_accept_eg3": p_groups[3],
                      "next_pe_accept": nxt["cycle"], "next_request_accept": max(reqs), "next_dependency_result_ready": max(prod_result) if prod_result else "NA",
                      "next_dependency_scoreboard_release": max(prod_score) if prod_score else "NA",
                      "next_vrf_candidate": max(cands), "next_vrf_grant": max(grants), "next_operand_valid": max(valids),
                      "next_operand_queue_pop": max(pops), "next_target_fu_ready_at_accept": target_ready_at_accept,
                      "next_fu_accept_eg0": n0, "next_fu_accept_eg1": n_groups[1], "next_fu_accept_eg2": n_groups[2], "next_fu_accept_eg3": n_groups[3],
                      "interval_cycles": interval, "useful_fu_service_cycles": stage_counts["USEFUL_FU_SERVICE"],
                      "dependency_not_ready_primary_cycles": stage_counts["DEPENDENCY_NOT_READY"],
                      "scoreboard_blocked_primary_cycles": stage_counts["SCOREBOARD_BLOCKED"],
                      "requester_not_candidate_primary_cycles": stage_counts["REQUESTER_NOT_CANDIDATE"],
                      "vrf_no_grant_primary_cycles": stage_counts["VRF_NO_GRANT"],
                      "operand_transport_primary_cycles": stage_counts["OPERAND_TRANSPORT_WAIT"],
                      "operand_queue_primary_cycles": stage_counts["OPERAND_QUEUE_WAIT"],
                      "target_fu_not_ready_primary_cycles": stage_counts["TARGET_FU_NOT_READY"],
                      "ready_but_not_accepted_primary_cycles": stage_counts["READY_BUT_NOT_ACCEPTED"],
                      "unexplained_primary_cycles": 0,
                      "dependency_not_ready_overlap_cycles": gate_counts["DEPENDENCY_NOT_READY"],
                      "scoreboard_blocked_overlap_cycles": gate_counts["SCOREBOARD_BLOCKED"],
                      "partition_check": "PASS" if sum(stage_counts.values()) == interval else "FAIL"}
            details.append(detail)

    write_csv(OUT_DETAIL, details)
    write_csv(OUT_CYCLES, cycles)
    summary: list[dict[str, object]] = []
    for edge in ("A->B", "B->C", "C->D", "D->E"):
        rows = [r for r in details if r["edge"] == edge]
        ints = [int(r["interval_cycles"]) for r in rows]
        summed = Counter()
        for row in rows:
            for k, v in row.items():
                if k.endswith("_cycles"):
                    summed[k] += int(v)
        summary.append({"edge": edge, "count": len(rows), "mean": f"{sum(ints)/len(ints):.3f}",
                        "p50": f"{pct(ints, .50):.1f}", "p90": f"{pct(ints, .90):.1f}",
                        "p99": f"{pct(ints, .99):.1f}", "max": max(ints), **summed})
    write_csv(OUT_SUMMARY, summary)

    bad = []
    if hw_on != 68791 or hw_off != 68791: bad.append(f"cycle-equivalence on={hw_on},off={hw_off}")
    if not success_on or not success_off: bad.append("success")
    if assertions: bad.append(f"monitor assertions={len(assertions)}")
    if len(blocks) != 1024: bad.append(f"A--E blocks={len(blocks)}")
    if duplicate_identities: bad.append(f"duplicate identities={len(duplicate_identities)}")
    if len(details) != 4096: bad.append(f"edge instances={len(details)}")
    if bad_lifecycle: bad.append(f"lifecycle/partition failures={len(bad_lifecycle)}")
    print(f"V12_BLOCKS={len(blocks)}")
    print(f"V12_EDGE_ROWS={len(details)}")
    print(f"V12_CYCLE_ROWS={len(cycles)}")
    print(f"V12_HW_CYCLES_ON_OFF={hw_on}/{hw_off}")
    print(f"V12_ASSERTIONS={len(assertions)}")
    for row in summary:
        print(f"V12_{row['edge']} count={row['count']} mean={row['mean']} p50={row['p50']} p99={row['p99']} max={row['max']}")
    if args.strict and bad:
        raise SystemExit("V12 strict failure: " + "; ".join(bad))
    if bad:
        print("V12_WARNINGS=" + "; ".join(bad))


if __name__ == "__main__":
    main()
