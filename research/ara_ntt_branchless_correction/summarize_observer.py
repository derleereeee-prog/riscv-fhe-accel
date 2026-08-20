#!/usr/bin/env python3
"""Count forward-only V5 observer accepts and retires by Ara VFU/opcode."""
import csv
import re
import sys
from collections import Counter
from pathlib import Path

root = Path(sys.argv[1])
pat = re.compile(r"ARA_V5_(VINSN_ACCEPT|VFU_ACCEPT|VINSN_DONE)\s+(.*)")
field = re.compile(r"(\w+)=([^\s]+)")
rows = []
for version in ("B0", "S1", "S2", "S3"):
    counters = Counter()
    for line in (root / f"observer_{version}.log").read_text(errors="replace").splitlines():
        match = pat.search(line)
        if not match:
            continue
        event, body = match.groups()
        values = dict(field.findall(body))
        vfu, op = values.get("vfu", ""), values.get("op", "")
        counters[(event, vfu, op)] += 1
    # Ara vfu=3/op=104 is vmsleu; vfu=0 is ordinary ALU.  vminu's encoded
    # opcode is discovered from the candidate-only delta rather than assumed.
    for (event, vfu, op), count in sorted(counters.items()):
        if (vfu, op) in (("3", "104"),) or vfu == "0":
            rows.append({"version": version, "event": event, "vfu": vfu,
                         "opcode": op, "count": count})
with (root / "observer_v5_counts.csv").open("w", newline="") as handle:
    writer = csv.DictWriter(handle, fieldnames=["version", "event", "vfu", "opcode", "count"])
    writer.writeheader()
    writer.writerows(rows)
