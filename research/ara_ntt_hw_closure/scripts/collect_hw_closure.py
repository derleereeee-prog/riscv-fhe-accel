#!/usr/bin/env python3
"""Reduce bind-only Ara NTT HW-closure RLE traces into reproducible CSVs."""
from __future__ import annotations

import argparse, csv, json, re
from collections import defaultdict
from pathlib import Path

FIELDS = re.compile(r"(\w+)=([^\s]+)")
STAGES = range(12)
LANE_KEYS = ("alu_busy", "mfpu_busy", "alu_src_wait", "mfpu_src_wait",
             "mfpu_fu_wait", "alu_fe_wait", "mfpu_fe_wait", "operand_wait",
             "vrf_active", "pe_backpressure", "any_compute_busy")
VLSU_KEYS = ("vlsu_busy", "load_busy", "store_busy", "load_fe_wait",
             "store_fe_wait", "ar_wait", "r_wait", "aw_wait", "w_wait",
             "ar_accept", "r_accept", "w_accept")

def fields(line: str) -> dict[str, int]:
    return {k: int(v, 0) for k, v in FIELDS.findall(line)}

def parse(log: Path):
    lanes: dict[int, list[dict]] = defaultdict(list)
    vlsu, marks, opv4, app_stage, hw_cycles = [], defaultdict(dict), [], {}, None
    for line in log.read_text(errors="replace").splitlines():
        if "ARA_HWC_LANE_STATE" in line:
            d = fields(line); lanes[d.pop("lane")].append(d)
        elif "ARA_HWC_VLSU_STATE" in line:
            vlsu.append(fields(line))
        elif "ARA_HWC_STAGE_" in line:
            d = fields(line)
            marks[d["stage"]]["begin" if "BEGIN" in line else "end"] = d["cycle"]
        elif "ARA_OPV4 lane=" in line:
            opv4.append(fields(line))
        elif "ARA_NTT_STAGE" in line:
            d = fields(line); app_stage[d["stage"]] = d
        elif "[hw-cycles]" in line:
            m = re.search(r"\[hw-cycles\]\s*(\d+)", line)
            if m: hw_cycles = int(m.group(1))
    end_cycles = max([x[-1]["cycle"] for x in lanes.values() if x] +
                     ([vlsu[-1]["cycle"]] if vlsu else [0]))
    # final monitor summary normally sets the exact runtime count; use it if present.
    for line in log.read_text(errors="replace").splitlines():
        if "ARA_HWC_LANE_SUMMARY" in line:
            end_cycles = max(end_cycles, fields(line)["cycles"])
        if "ARA_HWC_VLSU_SUMMARY" in line:
            end_cycles = max(end_cycles, fields(line)["cycles"])
    return lanes, vlsu, marks, opv4, app_stage, hw_cycles, end_cycles

def integrate(events: list[dict], start: int, end: int, keys):
    """RLE event at c is valid on [c,next event); report cycle sums per key."""
    out = {k: 0 for k in keys}
    if not events or end <= start: return out
    for i, ev in enumerate(events):
        a, b = ev["cycle"], events[i + 1]["cycle"] if i + 1 < len(events) else end
        a, b = max(a, start), min(b, end)
        if b > a:
            for k in keys: out[k] += (b - a) * ev.get(k, 0)
    return out

def stage_bounds(marks, total):
    bounds = {}
    for s in STAGES:
        if "begin" not in marks[s] or "end" not in marks[s]:
            raise ValueError(f"missing stage {s} marker: {marks[s]}")
        a, b = marks[s]["begin"], marks[s]["end"]
        if not 0 <= a < b <= total: raise ValueError(f"invalid stage {s}: {a}, {b}, total {total}")
        bounds[s] = (a, b)
    return bounds

def wall_union(lanes, vlsu, start, end, key):
    # Lane events are synchronous, so derive a union by sampling all change points.
    events = [e for xs in lanes.values() for e in xs] + list(vlsu)
    points = sorted({start, end, *[e["cycle"] for e in events if start <= e["cycle"] < end]})
    total = 0
    for a, b in zip(points, points[1:]):
        active = any(integrate(xs, a, b, (key,))[key] for xs in lanes.values())
        active |= bool(integrate(vlsu, a, b, (key,)).get(key, 0))
        if active: total += b - a
    return total

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--k0", type=Path, required=True); ap.add_argument("--h4", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args(); args.out.mkdir(parents=True, exist_ok=True)
    all_rows, stage_rows, stall_rows, evidence = [], [], [], {}
    for name, log, frozen in (("K0", args.k0, 382918), ("H4", args.h4, 359329)):
        lanes, vlsu, marks, opv4, app_stage, app_cycles, total = parse(log)
        if sorted(lanes) != [0, 1]: raise ValueError(f"{name}: expected two lane streams, got {sorted(lanes)}")
        bounds = stage_bounds(marks, total)
        # The bind monitor's end count must agree with application [hw-cycles].
        if app_cycles is not None and abs(total - app_cycles) > 2:
            raise ValueError(f"{name}: monitor cycles {total} != app cycles {app_cycles}")
        if app_cycles is not None and app_cycles != frozen:
            raise ValueError(f"{name}: expected frozen {frozen}, log reports {app_cycles}")
        full_lane = {k: sum(integrate(xs, 0, total, (k,))[k] for xs in lanes.values()) for k in LANE_KEYS}
        full_vlsu = integrate(vlsu, 0, total, VLSU_KEYS)
        row = {"version": name, "forward_cycles": app_cycles, "observer_cycles": total,
               "alu_util_pct": 100 * full_lane["alu_busy"] / (2 * total),
               "mfpu_util_pct": 100 * full_lane["mfpu_busy"] / (2 * total),
               "vlsu_util_pct": 100 * full_vlsu["vlsu_busy"] / total,
               "source_wait_lane_cycles": full_lane["alu_src_wait"] + full_lane["mfpu_src_wait"],
               "mfpu_source_wait_lane_cycles": full_lane["mfpu_src_wait"],
               "fu_busy_wait_lane_cycles": full_lane["mfpu_fu_wait"] + full_lane["alu_fe_wait"] + full_lane["mfpu_fe_wait"],
               "operand_wait_lane_cycles": full_lane["operand_wait"], "vrf_active_lane_cycles": full_lane["vrf_active"],
               "pe_backpressure_lane_cycles": full_lane["pe_backpressure"],
               "vlsu_address_wait_cycles": sum(full_vlsu[k] for k in ("ar_wait", "r_wait", "aw_wait", "w_wait")),
               "opv4_vrf_denials": sum(x.get("vrf_denials", 0) for x in opv4),
               "opv4_raw_scoreboard_stall": sum(x.get("raw_scoreboard_stall", 0) for x in opv4)}
        all_rows.append(row); evidence[name] = {"summary": row, "stage_bounds": bounds, "opv4": opv4}
        for s, (a, b) in bounds.items():
            ln = {k: sum(integrate(xs, a, b, (k,))[k] for xs in lanes.values()) for k in LANE_KEYS}
            vl = integrate(vlsu, a, b, VLSU_KEYS)
            stage_rows.append({"version":name, "stage":s, "start_cycle":a, "end_cycle":b, "stage_cycles":b-a,
                "alu_util_pct":100*ln["alu_busy"]/(2*(b-a)), "mfpu_util_pct":100*ln["mfpu_busy"]/(2*(b-a)),
                "vlsu_util_pct":100*vl["vlsu_busy"]/(b-a), "load_busy_pct":100*vl["load_busy"]/(b-a),
                "store_busy_pct":100*vl["store_busy"]/(b-a)})
            stall_rows.append({"version":name, "stage":s, "stage_cycles":b-a,
                **{k:ln[k] for k in ("alu_src_wait","mfpu_src_wait","mfpu_fu_wait","alu_fe_wait","mfpu_fe_wait","operand_wait","vrf_active","pe_backpressure")},
                **{k:vl[k] for k in ("load_fe_wait","store_fe_wait","ar_wait","r_wait","aw_wait","w_wait")}})
    for fn, rows in (("summary.csv",all_rows),("stage_utilization.csv",stage_rows),("stall_breakdown.csv",stall_rows)):
        with (args.out/fn).open("w",newline="") as f: w=csv.DictWriter(f,fieldnames=rows[0]); w.writeheader(); w.writerows(rows)
    (args.out/"metrics.json").write_text(json.dumps(evidence, indent=2, sort_keys=True)+"\n")

if __name__ == "__main__": main()
