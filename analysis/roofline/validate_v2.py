#!/usr/bin/env python3
"""Validate a frozen Roofline V2 CSV/log bundle without writing into it."""
import argparse, csv, re
from pathlib import Path

PAT = re.compile(r'ARA_ROOFV2 cycles=(\d+) ar=(\d+) aw=(\d+) r_beats=(\d+) w_beats=(\d+) read_bus_bytes=(\d+) write_strobe_bytes=(\d+)')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data-root', type=Path, default=Path('archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F01'))
    ap.add_argument('--output-root', type=Path, required=True)
    a = ap.parse_args(); root = a.data_root.resolve(); csv_path = root/'data/ara_fhe_roofline_v2.csv'
    if not csv_path.is_file(): raise SystemExit(f'missing CSV: {csv_path}')
    checked = 0
    for row in csv.DictReader(csv_path.open()):
        d = root/row['log_dir']; log = d/'run_1.log'
        if not log.is_file(): raise SystemExit(f'missing log: {log}')
        text = log.read_text(); m = PAT.search(text)
        if not m or 'SUCCESS' not in text or not (d/'app.elf').is_file() or not (d/'build.log').is_file():
            raise SystemExit(f'validation failed: {row["id"]}')
        fields=['axi_ar','axi_aw','axi_r_beats','axi_w_beats','axi_read_B','axi_write_B']
        if [int(x) for x in m.groups()[1:]] != [int(row[x]) for x in fields]: raise SystemExit(f'counter mismatch: {row["id"]}')
        cyc=int(re.search(r'\[hw-cycles\]:\s+(\d+)',text).group(1))
        if any(cyc != int(row[x]) for x in ('hw_cycles_run1','hw_cycles_run2','hw_cycles_run3','monitor_off_cycles')): raise SystemExit(f'cycle mismatch: {row["id"]}')
        checked += 1
    a.output_root.mkdir(parents=True, exist_ok=True)
    (a.output_root/'validation.txt').write_text(f'V2 validation passed for {checked} formal rows\ninput={root}\n')
    print(f'V2 validation passed for {checked} formal rows; output={a.output_root}')

if __name__ == '__main__': main()
