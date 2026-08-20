#!/usr/bin/env python3
"""Convert the compact HWC V1 counter dump into the closure CSV deliverables."""
import argparse, csv, json, re
from collections import defaultdict
from pathlib import Path

RX = re.compile(r"(\w+)=([^\s]+)")
def f(line): return {k:int(v,0) for k,v in RX.findall(line)}

def read(path):
  lane, vlsu, marks, opv4, appst, hw = defaultdict(dict), {}, defaultdict(dict), [], {}, None
  for line in path.read_text(errors='replace').splitlines():
    if 'ARA_HWC_LANE_STAGE' in line:
      d=f(line); lane[d.pop('stage')][d.pop('lane')]=d
    elif 'ARA_HWC_VLSU_STAGE' in line:
      d=f(line); vlsu[d.pop('stage')]=d
    elif 'ARA_HWC_STAGE_WINDOW' in line:
      d=f(line); marks[d['stage']]['begin']=d['begin']; marks[d['stage']]['end']=d['end']
    elif 'ARA_OPV4 lane=' in line: opv4.append(f(line))
    elif 'ARA_NTT_STAGE' in line:
      d=f(line); appst[d['stage']]=d
    elif '[hw-cycles]' in line:
      m=re.search(r'\[hw-cycles\]:\s*(\d+)',line); hw=int(m.group(1)) if m else hw
  if set(lane)!=set(range(12)) or any(set(lane[s])!={0,1} for s in range(12)): raise RuntimeError(f'missing lane stage data in {path}')
  if set(vlsu)!=set(range(12)): raise RuntimeError(f'missing VLSU stage data in {path}')
  if hw is None: raise RuntimeError(f'no [hw-cycles] in {path}')
  return lane,vlsu,marks,opv4,appst,hw

def main():
  p=argparse.ArgumentParser(); p.add_argument('--k0',type=Path,required=True); p.add_argument('--h4',type=Path,required=True); p.add_argument('--out',type=Path,required=True); a=p.parse_args(); a.out.mkdir(parents=True,exist_ok=True)
  summary=[]; util=[]; stalls=[]; evidence={}
  # The frozen forward-only observer harness prints a runtime window distinct
  # from the canonical whole-app forward rdcycle.  These are its archived
  # reference windows; canonical values are retained separately in the report.
  for ver,path,frozen in [('K0',a.k0,382688),('H4',a.h4,358854)]:
    lane,vl,marks,opv4,appst,cyc=read(path)
    # App [hw-cycles] is a harness boundary; stage windows are validated below
    # against the frozen profile, rather than equating the two counters.
    total=defaultdict(int); tv=defaultdict(int)
    for s in range(12):
      if set(marks[s])!={'begin','end'}: raise RuntimeError(f'{ver} missing marker {s}')
      n=marks[s]['end']-marks[s]['begin']
      if n<=0: raise RuntimeError(f'{ver} invalid stage {s}')
      if s not in appst or appst[s]['cycles'] != n: raise RuntimeError(f'{ver} stage {s} profile mismatch')
      ll={k:lane[s][0][k]+lane[s][1][k] for k in lane[s][0]}
      for k,x in ll.items(): total[k]+=x
      for k,x in vl[s].items(): tv[k]+=x
      util.append(dict(version=ver,stage=s,start_cycle=marks[s]['begin'],end_cycle=marks[s]['end'],stage_cycles=n,alu_util_pct=100*ll['alu_busy']/(2*n),mfpu_util_pct=100*ll['mfpu_busy']/(2*n),vlsu_util_pct=100*vl[s]['vlsu_busy']/n,load_busy_pct=100*vl[s]['load_busy']/n,store_busy_pct=100*vl[s]['store_busy']/n))
      stalls.append(dict(version=ver,stage=s,stage_cycles=n,alu_src_wait=ll['alu_src_wait'],mfpu_src_wait=ll['mfpu_src_wait'],mfpu_fu_wait=ll['mfpu_fu_wait'],alu_fe_wait=ll['alu_fe_wait'],mfpu_fe_wait=ll['mfpu_fe_wait'],operand_wait=ll['operand_wait'],vrf_active=ll['vrf_active'],pe_backpressure=ll['pe_backpressure'],load_fe_wait=vl[s]['load_fe_wait'],store_fe_wait=vl[s]['store_fe_wait'],ar_wait=vl[s]['ar_wait'],r_wait=vl[s]['r_wait'],aw_wait=vl[s]['aw_wait'],w_wait=vl[s]['w_wait']))
    row=dict(version=ver,forward_cycles=cyc,alu_util_pct=100*total['alu_busy']/(2*cyc),mfpu_util_pct=100*total['mfpu_busy']/(2*cyc),vlsu_util_pct=100*tv['vlsu_busy']/cyc,source_wait_lane_cycles=total['alu_src_wait']+total['mfpu_src_wait'],mfpu_source_wait_lane_cycles=total['mfpu_src_wait'],fu_busy_wait_lane_cycles=total['mfpu_fu_wait']+total['alu_fe_wait']+total['mfpu_fe_wait'],operand_wait_lane_cycles=total['operand_wait'],vrf_active_lane_cycles=total['vrf_active'],pe_backpressure_lane_cycles=total['pe_backpressure'],vlsu_address_wait_cycles=tv['ar_wait']+tv['r_wait']+tv['aw_wait']+tv['w_wait'],opv4_vrf_denials=sum(x.get('vrf_denials',0) for x in opv4),opv4_raw_scoreboard_stall=sum(x.get('raw_scoreboard_stall',0) for x in opv4))
    summary.append(row); evidence[ver]=dict(summary=row,markers=marks,app_stage=appst,opv4=opv4)
  for name,rows in [('summary.csv',summary),('stage_utilization.csv',util),('stall_breakdown.csv',stalls)]:
    with (a.out/name).open('w',newline='') as o: w=csv.DictWriter(o,fieldnames=rows[0]); w.writeheader(); w.writerows(rows)
  (a.out/'metrics.json').write_text(json.dumps(evidence,indent=2)+'\n')
if __name__=='__main__': main()
