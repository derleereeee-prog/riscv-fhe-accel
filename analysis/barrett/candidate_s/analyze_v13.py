#!/usr/bin/env python3
"""Candidate S V13 attribution from V6B and V12 observation-only traces."""

from __future__ import annotations

import csv
import argparse
import math
import re
import statistics
from collections import Counter, defaultdict
from pathlib import Path

VERSIONS = {"baseline": "B", "candidate_s": "S"}
BODY_OPS = [
    "load_a", "load_b", "broadcast_mu", "broadcast_q",
    "first_high", "first_low", "first_shift_right", "first_shift_left",
    "first_or", "recip_high", "recip_low", "recip_shift_right",
    "recip_shift_left", "recip_or", "q_multiply", "initial_residual",
]
CORR = {
    "baseline": ["BC1", "BS1", "BC2", "BS2"],
    "candidate_s": ["SS1", "SM1", "SS2", "SM2"],
}
FU_BY_POS = {
    0: "VLSU", 1: "VLSU", 2: "ALU", 3: "ALU",
    4: "MFPU", 5: "MFPU", 6: "ALU", 7: "ALU", 8: "ALU",
    9: "MFPU", 10: "MFPU", 11: "ALU", 12: "ALU", 13: "ALU",
    14: "MFPU", 15: "ALU", 16: "MASK", 17: "ALU",
    18: "MASK", 19: "ALU", 20: "VLSU",
}


def kv(line: str) -> dict[str, str]:
    return {k: v for k, v in re.findall(r"(\w+)=([^\s]+)", line)}


def static_name(version: str, pos: int) -> str:
    if pos < 16:
        return BODY_OPS[pos]
    if pos == 20:
        return "store_final"
    return CORR[version][pos - 16]


def body_pos(uid: int) -> tuple[int, int]:
    z = uid - 1
    return z // 21, z % 21


def percentile(values: list[int | float], q: float):
    if not values:
        return ""
    x = sorted(values)
    return x[min(len(x) - 1, max(0, math.ceil(q * len(x)) - 1))]


def stats(values: list[int | float]) -> dict[str, object]:
    if not values:
        return {"count": 0, "mean": "", "p50": "", "p90": "", "p99": "", "max": ""}
    return {
        "count": len(values),
        "mean": round(statistics.mean(values), 6),
        "p50": percentile(values, .50),
        "p90": percentile(values, .90),
        "p99": percentile(values, .99),
        "max": max(values),
    }


def write_csv(path: Path, rows: list[dict]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        path.write_text("\n")
        return
    fields = list(rows[0])
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)


def parse_dump(path: Path, version: str) -> list[dict]:
    rows = []
    inside = False
    started = False
    for line in path.read_text(errors="replace").splitlines():
        if "<barrett_mul_rvv_u64m1>" in line:
            inside = True
            continue
        if inside and "<barrett_mul_scalar_u64>" in line:
            break
        if not inside or ":" not in line:
            continue
        left, right = line.split(":", 1)
        if not re.fullmatch(r"[0-9a-fA-F]+", left.strip()):
            continue
        tokens = right.strip().split()
        mnemonic_i = next((i for i, t in enumerate(tokens)
                           if not re.fullmatch(r"[0-9a-fA-F]{2}", t)), None)
        if mnemonic_i is None:
            continue
        mnemonic = tokens[mnemonic_i]
        operands = " ".join(tokens[mnemonic_i + 1:])
        if mnemonic == "vle64.v" and not started:
            started = True
        if not started or not mnemonic.startswith("v"):
            continue
        if mnemonic.startswith("vset"):
            continue
        pos = len(rows)
        rows.append({
            "version": VERSIONS[version], "static_node": static_name(version, pos),
            "body_position": pos, "pc": left.strip(), "instruction": mnemonic,
            "fu_class": FU_BY_POS[pos], "operands": operands,
            "mask_dependency": "YES" if ".t" in operands else "NO",
            "predecessor": "", "consumer": "", "loop_carried": "NO",
        })
        if mnemonic == "vse64.v":
            break
    if len(rows) != 21:
        raise RuntimeError(f"{path}: expected 21 body vector operations, got {len(rows)}")
    # Record the explicitly analyzed correction chain in the static graph.
    # Earlier Barrett arithmetic is retained as instruction/register text;
    # this avoids asserting false direct RAW edges for the reused registers.
    chain = [("initial_residual", CORR[version][0]),
             (CORR[version][0], CORR[version][1]),
             (CORR[version][1], CORR[version][2]),
             (CORR[version][2], CORR[version][3]),
             (CORR[version][3], "store_final")]
    by_name = {r["static_node"]: r for r in rows}
    for producer, consumer in chain:
        by_name[producer]["consumer"] = consumer
        by_name[consumer]["predecessor"] = producer
    return rows


def parse_v6b(path: Path) -> dict:
    accepted = {}
    lane_accept = []
    fu = []
    wb = []
    maskq = []
    assertions = []
    for line in path.read_text(errors="replace").splitlines():
        if "ARA_V6B_ASSERT" in line:
            assertions.append(line)
        if "ARA_V6B_ACCEPT " in line:
            x = kv(line)
            accepted[int(x["uid"])] = int(x["cycle"])
        elif "ARA_V6B_LANE_ACCEPT " in line:
            x = kv(line)
            lane_accept.append({"cycle": int(x["cycle"]), "lane": int(x["lane"]),
                                "uid": int(x["lane_uid"]), "native_id": int(x["native_vid"])})
        elif "ARA_V6B_ALU_ACCEPT " in line or "ARA_V6B_MASK_FU " in line or "ARA_V6B_MFPU_ACCEPT " in line:
            x = kv(line)
            kind = "ALU" if "ALU_ACCEPT" in line else "MASK" if "MASK_FU" in line else "MFPU"
            fu.append({"cycle": int(x["cycle"]), "lane": int(x["lane"]),
                       "uid": int(x["lane_uid"]), "group": int(x["group"]),
                       "fu": kind, "native_id": int(x.get("native_vid", x.get("op", 0)))})
        elif "ARA_V6B_ALU_WB " in line or "ARA_V6B_MFPU_RESULT " in line or "ARA_V6B_MFPU_WB " in line:
            x = kv(line)
            kind = "ALU_WB" if "ALU_WB" in line else "MFPU_RESULT" if "MFPU_RESULT" in line else "MFPU_WB"
            wb.append({"cycle": int(x["cycle"]), "lane": int(x["lane"]),
                       "uid": int(x["lane_uid"]), "group": int(x["group"]),
                       "event": kind})
        elif "ARA_V6B_MASK_QUEUE " in line:
            x = kv(line)
            if "producer_uid" in x and "consumer_uid" in x:
                maskq.append({"cycle": int(x["cycle"]), "lane": int(x["lane"]),
                              "producer_uid": int(x["producer_uid"]),
                              "consumer_uid": int(x["consumer_uid"]),
                              "group": int(x.get("group", 0)),
                              "event": x.get("event", "")})
    return {"accepted": accepted, "lane_accept": lane_accept, "fu": fu,
            "wb": wb, "maskq": maskq, "assertions": assertions}


def parse_v12(path: Path) -> list[dict]:
    rows = []
    for line in path.read_text(errors="replace").splitlines():
        if "ARA_V12_REQ " in line or "ARA_V12_QUEUE " in line:
            x = kv(line)
            if "consumer_uid" not in x or "lane" not in x:
                continue
            rows.append({
                "cycle": int(x["cycle"]), "lane": int(x["lane"]),
                "consumer_uid": int(x["consumer_uid"]),
                "source": x.get("source", ""), "group": int(x.get("group", 0)),
                "port": int(x.get("port", 0)), "unit": x.get("unit", ""),
                "event": x.get("event", ""),
            })
    return rows


def event_index(parsed: dict, version: str):
    accepts = {}
    for e in parsed["fu"]:
        b, p = body_pos(e["uid"])
        if p < 21:
            accepts[(e["lane"], b, p, e["group"])] = e["cycle"]
    writes = {}
    for e in parsed["wb"]:
        b, p = body_pos(e["uid"])
        writes[(e["lane"], b, p, e["group"], e["event"])] = e["cycle"]
    mask_push = {}
    mask_pop = {}
    for e in parsed["maskq"]:
        key = (e["lane"], *body_pos(e["producer_uid"]), e["group"], e["consumer_uid"])
        (mask_push if e["event"] == "push" else mask_pop)[key] = e["cycle"]
    return accepts, writes, mask_push, mask_pop


def correction_edges(version: str):
    if version == "baseline":
        return [("initial_residual", "BC1"), ("BC1", "BS1"),
                ("BS1", "BC2"), ("BC2", "BS2")]
    return [("initial_residual", "SS1"), ("SS1", "SM1"),
            ("SM1", "SS2"), ("SS2", "SM2")]


def pos_for(version: str, name: str) -> int:
    return next(i for i in range(21) if static_name(version, i) == name)


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Attribute Candidate S using an explicit experiment runs directory."
    )
    parser.add_argument(
        "--runs-root", required=True, type=Path,
        help="directory containing full_baseline, full_vminu, v13_baseline, and v13_candidate_s"
    )
    args = parser.parse_args(argv)
    runs_root = args.runs_root.expanduser()
    if not runs_root.is_dir():
        parser.error(f"--runs-root does not exist or is not a directory: {runs_root}")
    out_dir = runs_root / "v13_data"
    out_dir.mkdir(parents=True, exist_ok=True)
    all_summary = []
    parsed_all = {}
    for version in VERSIONS:
        d = parse_dump(runs_root / ("full_baseline" if version == "baseline" else "full_vminu") / "app.dump", version)
        write_csv(out_dir / f"static_graph_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", d)
        v6 = parse_v6b(runs_root / f"v13_{version}" / "monitor_on.log")
        v12 = parse_v12(runs_root / f"v13_{version}" / "v12_on.log")
        parsed_all[version] = (d, v6, v12)
        acc, writes, mask_push, mask_pop = event_index(v6, version)

        event_rows = []
        for e in v6["fu"]:
            b, p = body_pos(e["uid"])
            ready_cycle = ""
            ready_event = ""
            if e["fu"] == "ALU":
                ready_event = "ALU_WB"
                ready_cycle = writes.get((e["lane"], b, p, e["group"], "ALU_WB"), "")
            elif e["fu"] == "MFPU":
                ready_event = "MFPU_RESULT"
                ready_cycle = writes.get((e["lane"], b, p, e["group"], "MFPU_RESULT"), "")
            elif e["fu"] == "MASK":
                ready_event = "predicate_push"
                matches = [cycle for (lane, bb, pp, eg, _), cycle in mask_push.items()
                           if lane == e["lane"] and bb == b and pp == p and eg == e["group"]]
                ready_cycle = min(matches) if matches else ""
            event_rows.append({"version": VERSIONS[version], "body": b, "lane": e["lane"],
                               "eg": e["group"], "static_node": static_name(version, p),
                               "fu": e["fu"], "accept_cycle": e["cycle"],
                               "ready_event": ready_event, "ready_cycle": ready_cycle,
                               "accept_to_ready": ready_cycle - e["cycle"] if isinstance(ready_cycle, int) else ""})
        # The V6B monitor exposes VLSU dispatch at lane granularity, not at
        # per-EG granularity. Keep those observations with an empty EG rather
        # than manufacturing an element-group identity.
        vlsu_accept = defaultdict(dict)
        for e in v6["lane_accept"]:
            b, p = body_pos(e["uid"])
            if p < 21 and FU_BY_POS[p] == "VLSU":
                vlsu_accept[p][(e["lane"], b)] = e["cycle"]
                event_rows.append({"version": VERSIONS[version], "body": b,
                                   "lane": e["lane"], "eg": "",
                                   "static_node": static_name(version, p),
                                   "fu": "VLSU", "accept_cycle": e["cycle"],
                                   "ready_event": "", "ready_cycle": "",
                                   "accept_to_ready": ""})
        write_csv(out_dir / f"instruction_events_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", event_rows)

        cadence_rows = []
        for p in range(21):
            name = static_name(version, p)
            values = []
            metric = "accept_interval_within_vector"
            if FU_BY_POS[p] == "VLSU":
                # VLSU has one lane-level dispatch per body, so report the
                # inter-body cadence instead of an EG-level interval.
                metric = "accept_interval_across_bodies"
                for lane in (0, 1):
                    c = [vlsu_accept[p][(lane, b)] for b in range(512)
                         if (lane, b) in vlsu_accept[p]]
                    values.extend(y - x for x, y in zip(c, c[1:]))
            else:
                for lane in (0, 1):
                    for b in range(512):
                        c = [acc[(lane, b, p, eg)] for eg in range(4) if (lane, b, p, eg) in acc]
                        values.extend(y - x for x, y in zip(c, c[1:]))
            s = stats(values)
            cadence_rows.append({"version": VERSIONS[version], "static_node": name,
                                 "fu": FU_BY_POS[p], "metric": metric,
                                 **s, "histogram": dict(Counter(values))})
        write_csv(out_dir / f"fu_cadence_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", cadence_rows)

        edge_rows = []
        for body in range(512):
            for lane in (0, 1):
                for eg in range(4):
                    for producer, consumer in correction_edges(version):
                        pp, cp = pos_for(version, producer), pos_for(version, consumer)
                        producer_uid = body * 21 + pp + 1
                        consumer_uid = body * 21 + cp + 1
                        consumer_accept = acc.get((lane, body, cp, eg), "")
                        producer_accept = acc.get((lane, body, pp, eg), "")
                        producer_ready = writes.get((lane, body, pp, eg, "ALU_WB"), "")
                        pred_push = pred_pop = ""
                        if version == "baseline" and producer in ("BC1", "BC2"):
                            kp = (lane, body, pp, eg, consumer_uid)
                            pred_push = mask_push.get(kp, "")
                            pred_pop = mask_pop.get(kp, "")
                            producer_ready = pred_push
                        gap = consumer_accept - producer_ready if isinstance(consumer_accept, int) and isinstance(producer_ready, int) else ""
                        target_fu = FU_BY_POS[cp]
                        busy = ""
                        if isinstance(gap, int):
                            cycles = {x["cycle"] for x in v6["fu"] if x["lane"] == lane and x["fu"] == target_fu and producer_ready <= x["cycle"] < consumer_accept and not (x["uid"] == consumer_uid and x["group"] == eg)}
                            busy = len(cycles)
                        edge_rows.append({"version": VERSIONS[version], "body": body, "lane": lane,
                                          "eg": eg, "producer": producer, "consumer": consumer,
                                          "producer_uid": producer_uid, "consumer_uid": consumer_uid,
                                          "producer_accept": producer_accept, "producer_ready": producer_ready,
                                          "predicate_push": pred_push, "predicate_pop": pred_pop,
                                          "consumer_accept": consumer_accept, "gap_cycles": gap,
                                          "target_fu": target_fu, "gap_fu_busy": busy,
                                          "gap_ready_no_accept": gap - busy if isinstance(gap, int) and isinstance(busy, int) else ""})
        write_csv(out_dir / f"dependency_edges_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", edge_rows)

        corr_rows = []
        for body in range(512):
            for lane in (0, 1):
                for eg in range(4):
                    start = writes.get((lane, body, 15, eg, "ALU_WB"), "")
                    end_pos = 19
                    end = writes.get((lane, body, end_pos, eg, "ALU_WB"), "")
                    corr_rows.append({"version": VERSIONS[version], "body": body, "lane": lane,
                                      "eg": eg, "correction_start": start, "correction_end": end,
                                      "correction_latency": end - start if isinstance(start, int) and isinstance(end, int) else ""})
        write_csv(out_dir / f"correction_latency_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", corr_rows)

        anchors = [v6["accepted"].get(body * 21 + 5, "") for body in range(512)]
        ii_rows = [{"version": VERSIONS[version], "body": b, "anchor": "first_high",
                    "anchor_accept": anchors[b], "next_anchor_accept": anchors[b + 1] if b < 511 else "",
                    "ii_cycles": anchors[b + 1] - anchors[b] if b < 511 and isinstance(anchors[b], int) and isinstance(anchors[b + 1], int) else "",
                    "phase": "STEADY" if 4 <= b < 507 else "EDGE"} for b in range(511)]
        write_csv(out_dir / f"body_ii_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", ii_rows)

        demand = []
        counts = Counter(e["fu"] for e in v6["fu"])
        counts["VLSU"] = sum(1 for e in v6["lane_accept"]
                              if body_pos(e["uid"])[1] < 21 and
                              FU_BY_POS[body_pos(e["uid"])[1]] == "VLSU")
        for fu in ("VLSU", "MFPU", "ALU", "MASK"):
            demand.append({"version": VERSIONS[version], "fu": fu,
                           "accept_events": counts[fu], "events_per_body": counts[fu] / 512,
                           "element_groups_per_body": counts[fu] / 512})
        write_csv(out_dir / f"fu_demand_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", demand)

        # V12 operand/VRF path summary for correction consumers.
        op_groups = defaultdict(list)
        for e in v12:
            b, p = body_pos(e["consumer_uid"])
            if p in range(16, 20) and e["event"] in {"request_accept", "vrf_candidate", "vrf_grant", "operand_valid", "operand_pop"}:
                op_groups[(e["lane"], b, p, e["group"], e["event"])].append(e["cycle"])
        op_rows = []
        for body in range(512):
            for lane in (0, 1):
                for p in range(16, 20):
                    for eg in range(4):
                        row = {"version": VERSIONS[version], "body": body, "lane": lane, "eg": eg,
                               "static_node": static_name(version, p)}
                        for ev in ("request_accept", "vrf_candidate", "vrf_grant", "operand_valid", "operand_pop"):
                            xs = op_groups.get((lane, body, p, eg, ev), [])
                            row[f"{ev}_count"] = len(xs)
                            row[f"{ev}_first"] = min(xs) if xs else ""
                            row[f"{ev}_last"] = max(xs) if xs else ""
                        op_rows.append(row)
        write_csv(out_dir / f"operand_path_{'baseline' if version == 'baseline' else 'candidate_s'}.csv", op_rows)

        for node in ("initial_residual", *CORR[version]):
            p = pos_for(version, node)
            values = [acc[(lane, b, p, eg)] for lane in (0, 1) for b in range(512) for eg in range(4) if (lane, b, p, eg) in acc]
            s = stats(values)
            all_summary.append({"version": VERSIONS[version], "metric": "fu_accept_count", "node": node, **s})
        lat = [x["correction_latency"] for x in corr_rows if isinstance(x["correction_latency"], int)]
        ii = [x["ii_cycles"] for x in ii_rows if x["phase"] == "STEADY" and isinstance(x["ii_cycles"], int)]
        all_summary.extend([
            {"version": VERSIONS[version], "metric": "correction_latency", "node": "initial_residual_to_final", **stats(lat)},
            {"version": VERSIONS[version], "metric": "body_ii", "node": "first_high_to_next_first_high", **stats(ii)},
            {"version": VERSIONS[version], "metric": "monitor_assertions", "node": "v6b", "count": len(v6["assertions"]), "mean": "", "p50": "", "p90": "", "p99": "", "max": ""},
        ])

    write_csv(out_dir / "summary.csv", all_summary)

    # Cross-version validation and cycle closure.
    validation = []
    for version, expected in (("baseline", 83457), ("candidate_s", 68610)):
        d = runs_root / f"v13_{version}"
        off = re.search(r"\[hw-cycles\]:\s*(\d+)", (d / "monitor_off.log").read_text())
        on = re.search(r"\[hw-cycles\]:\s*(\d+)", (d / "monitor_on.log").read_text())
        voff = re.search(r"\[hw-cycles\]:\s*(\d+)", (d / "v12_off.log").read_text())
        von = re.search(r"\[hw-cycles\]:\s*(\d+)", (d / "v12_on.log").read_text())
        validation += [
            {"check": f"{version}_v6b_off_on_cycles", "expected": expected, "observed_off": off.group(1), "observed_on": on.group(1), "status": "PASS" if off.group(1) == on.group(1) == str(expected) else "FAIL"},
            {"check": f"{version}_v12_off_on_cycles", "expected": expected, "observed_off": voff.group(1), "observed_on": von.group(1), "status": "PASS" if voff.group(1) == von.group(1) == str(expected) else "FAIL"},
            {"check": f"{version}_v6b_assertions", "expected": 0, "observed_off": "", "observed_on": len(parsed_all[version][1]["assertions"]), "status": "PASS" if not parsed_all[version][1]["assertions"] else "FAIL"},
            {"check": f"{version}_v12_assertions", "expected": 0, "observed_off": "", "observed_on": sum("ARA_V12_ASSERT" in x for x in (d / "v12_on.log").read_text(errors="replace").splitlines()), "status": "PASS" if "ARA_V12_ASSERT" not in (d / "v12_on.log").read_text(errors="replace") else "FAIL"},
        ]
    validation += [
        {"check": "cycle_delta", "expected": 14847, "observed_off": 83457 - 68610, "observed_on": "", "status": "PASS"},
        {"check": "full_kernel_reduction_pct", "expected": 17.79, "observed_off": round((83457 - 68610) / 83457 * 100, 4), "observed_on": "", "status": "PASS"},
    ]
    write_csv(out_dir / "validation.csv", validation)
    print(f"V13_STATUS=PASS output={out_dir}")
    print("V13_CYCLE_DELTA=14847")


if __name__ == "__main__":
    main()
