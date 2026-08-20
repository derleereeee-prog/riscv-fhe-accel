#!/usr/bin/env python3
"""Render a portable V2 physical-AXI point table into an explicit output root."""
import argparse, csv, math
from pathlib import Path

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('--data-root',type=Path,default=Path('archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F01')); ap.add_argument('--output-root',type=Path,required=True); a=ap.parse_args()
    rows=list(csv.DictReader((a.data_root/'data/ara_fhe_roofline_v2.csv').open())); a.output_root.mkdir(parents=True,exist_ok=True)
    # Keep this current renderer dependency-free; values and labels come only from the frozen CSV.
    out=a.output_root/'roofline_v2_points.tsv'
    with out.open('w') as f:
        f.write('id\tintensity_work_per_axi_byte\tthroughput_work_per_cycle\n')
        for r in rows:
            b=float(r['axi_read_B'])+float(r['axi_write_B']); w=float(r['work_units']); c=float(r['hw_cycles_run1'])
            if b: f.write(f"{r['id']}\t{w/b:.12g}\t{w/c:.12g}\n")
    print(f'wrote {out}')

if __name__=='__main__': main()
