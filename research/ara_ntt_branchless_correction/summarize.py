#!/usr/bin/env python3
"""Summarize the frozen B0/S1/S2/S3 NTT correction staircase."""
import csv
import re
import sys
from pathlib import Path

run_root = Path(sys.argv[1])
versions = ("B0", "S1", "S2", "S3")
rx = {
    "forward_cycles": re.compile(r"\[rvv-forward-cycles\]:\s*(\d+)"),
    "inverse_cycles": re.compile(r"\[rvv-inverse-cycles\]:\s*(\d+)"),
    "roundtrip_cycles": re.compile(r"\[rvv-roundtrip-cycles\]:\s*(\d+)"),
    "hw_cycles": re.compile(r"\[hw-cycles\]:\s*(\d+)"),
    "forward_layout": re.compile(r"forward-kl-layout first4=([^\n]+)"),
}

rows = []
for version in versions:
    directory = run_root / version
    text = (directory / "run.log").read_text(errors="replace")
    row = {"version": version}
    for key, pattern in rx.items():
        match = pattern.search(text)
        row[key] = match.group(1) if match else ""
    row["roundtrip_1024"] = "PASS" if "SUCCESS" in text and "FAIL " not in text else "FAIL"
    dump = (directory / "app.dump").read_text(errors="replace")
    forward = dump.split("<ntt_korn_lambiote_vector_static>", 1)[1].split(
        "<intt_pease_vector_static>", 1)[0]
    row["static_forward_vminu"] = len(re.findall(r"\bvminu\.vv\b", forward))
    row["static_forward_vmsleu"] = len(re.findall(r"\bvmsleu\.vv\b", forward))
    row["static_forward_masked_correction"] = len(
        re.findall(r"v(?:sub|add)\.vv\s+[^\n]*v0\.t", forward))
    row["dynamic_removed_compares"] = {"B0": 0, "S1": 640, "S2": 1280, "S3": 1920}[version]
    row["dynamic_added_vminu"] = row["dynamic_removed_compares"]
    rows.append(row)

base = int(rows[0]["forward_cycles"])
prior = base
for row in rows:
    current = int(row["forward_cycles"])
    row["delta_vs_B0"] = current - base
    row["reduction_vs_B0_pct"] = f"{(base - current) * 100 / base:.4f}"
    row["speedup_vs_B0"] = f"{base / current:.6f}"
    row["marginal_vs_prior"] = current - prior
    prior = current

fields = list(rows[0])
with (run_root / "results.csv").open("w", newline="") as handle:
    writer = csv.DictWriter(handle, fieldnames=fields)
    writer.writeheader()
    writer.writerows(rows)
