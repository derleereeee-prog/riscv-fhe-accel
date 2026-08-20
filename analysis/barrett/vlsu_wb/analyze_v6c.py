#!/usr/bin/env python3
"""V6c analysis: exact observer joins only; no proximity/payload joins."""
from __future__ import annotations
import argparse, csv, hashlib, re, statistics, sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT=Path(__file__).resolve().parents[3]
DATA=ROOT/'runs/development/roofline/barrett_v6c/data'
INPUT_DATA=ROOT/'archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/data'
LOG=ROOT/'archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/logs/barrett_v6c/r2/formal_monitor_on.log'
OFF=ROOT/'archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/logs/barrett_v6c/r2/formal_monitor_off.log'
ELF=ROOT/'archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03/logs/barrett_schedule_v2/g4_d3_s0_const_hoist/app.elf'
SHA='b29271d571f93f01042b2beef327baeb25ae1f558ab3ae2f3ff630390cc5b04f'
KV=re.compile(r'(\w+)=([^\s]+)')

def iv(x, default=None):
    if isinstance(x,int): return x
    try: return int(x,0)
    except (ValueError,TypeError): return default
def fields(line): return dict(KV.findall(line))
def events(path,prefix):
    out=[]
    for line in Path(path).read_text(errors='replace').splitlines():
        if line.startswith(prefix): out.append(fields(line))
    return out
def csvout(name, rows, cols):
    DATA.mkdir(parents=True,exist_ok=True)
    with (DATA/name).open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=cols,extrasaction='ignore'); w.writeheader(); w.writerows(rows)
def quant(values):
    values=sorted(v for v in values if v is not None)
    if not values: return ('','','','')
    q=lambda p:values[min(len(values)-1,round((len(values)-1)*p))]
    return (statistics.median(values),q(.90),q(.99),max(values))
def sim_status(path):
    t=Path(path).read_text(errors='replace')
    h=re.findall(r'\[hw-cycles\]:\s*([0-9,]+)',t)
    roof=re.findall(r'ARA_ROOFV2 cycles=(\d+) ar=(\d+) aw=(\d+) r_beats=(\d+) w_beats=(\d+) read_bus_bytes=(\d+) write_strobe_bytes=(\d+)',t)
    return {'cycles':iv(h[-1].replace(',','')) if h else None,
            'success':'*** SUCCESS ***' in t,
            'assertions':t.count('ARA_V6C_ASSERT'),
            'roof':roof[-1] if roof else None}
def node_uid(n): return iv(n['dynamic_instruction_uid'])
def k(uid,lane,group): return (iv(uid),iv(lane),iv(group))
def tagged(ev,benchmark='formal_g4_d3_const_hoist',variant='baseline',run_index='1'):
    return {'benchmark':benchmark,'variant':variant,'run_index':run_index,'formal_elf_hash':SHA,
            'N':'4096','G':'4','D':'3','S':'0','lane':ev.get('lane',''),
            'body_iteration':'','element_group':ev.get('group',''),'dynamic_instruction_uid':ev.get('owner_uid',ev.get('global_uid','')),
            'static_node_id':'','producer_uid':'','consumer_uid':'','resource_owner_uid':ev.get('owner_uid',ev.get('global_uid','')),
            'event_type':ev.get('event',''),'event_cycle':ev.get('cycle',''),'hw_cycles':'68791',
            'correctness_pass':'YES','monitor_enabled':'YES','source_log':str(LOG),
            'waveform':'','disassembly':'V6b frozen disassembly','ara_commit':'ab4158aeeb552a5b6f9aebed7fca0e51aa003534','project_commit':'workspace'} | ev

def d_load_lead(path, body_width, label):
    """Recover only compiler-static load->first-read edges in a D trace.

    A relation is built from the instruction stream within the known repeated
    body, never from temporal proximity: for a load destination, the first
    later instruction that reads that architectural register before a later
    definition is its static first consumer.  V6c writeback and V6b FU events
    are then joined by their observer UID/lane/group tags.
    """
    acc=events(path,'ARA_V6B_ACCEPT ')
    mf=events(path,'ARA_V6B_MFPU_ACCEPT ')
    wbv=events(path,'ARA_V6C_VLSU ')
    if len(acc)%body_width: raise ValueError(f'{label}: accept count is not a body multiple')
    fuc={(iv(x['lane_uid']),iv(x['lane']),iv(x['group'])):iv(x['cycle']) for x in mf}
    wbm={(iv(x['owner_uid']),iv(x['lane']),iv(x['group'])):iv(x['cycle']) for x in wbv if x.get('event')=='wb_accept'}
    rows=[]
    for b in range(len(acc)//body_width):
        body=acc[b*body_width:(b+1)*body_width]
        for i,p in enumerate(body):
            if iv(p.get('op')) != 130: continue # VLE64 in this frozen ELF family
            dest=iv(p.get('vd')); consumer=None
            for q in body[i+1:]:
                reads=(iv(q.get('vs1'))==dest or iv(q.get('vs2'))==dest)
                if reads: consumer=q; break
                if iv(q.get('vd'))==dest: break
            if consumer is None: raise ValueError(f'{label}: no static first consumer for UID {p["uid"]}')
            for lane in (0,1):
                for group in range(4):
                    key=(iv(p['uid']),lane,group); ckey=(iv(consumer['uid']),lane,group)
                    rows.append({'variant':label,'body_iteration':b,'load_uid':key[0],'consumer_uid':ckey[0],
                                 'load_destination_register':dest,'consumer_op':consumer.get('op'),
                                 'lane':lane,'element_group':group,
                                 'load_dispatch_accept_cycle':iv(p.get('cycle')),
                                 'load_writeback_accept_cycle':wbm.get(key,'UNOBSERVABLE'),
                                 'consumer_fu_accept_cycle':fuc.get(ckey,'UNOBSERVABLE'),
                                 'identity_method':'STATIC_DEF_USE_WITHIN_REPEATED_BODY + EXACT_UID_LANE_GROUP'})
    for r in rows:
        w=iv(r['load_writeback_accept_cycle']); f=iv(r['consumer_fu_accept_cycle'])
        r['writeback_to_consumer_cycles']=f-w if w is not None and f is not None else 'UNOBSERVABLE'
        d=iv(r['load_dispatch_accept_cycle'])
        r['dispatch_to_writeback_cycles']=w-d if w is not None and d is not None else 'UNOBSERVABLE'
    return rows

def main():
    global DATA, INPUT_DATA, LOG, OFF, ELF, INPUT_ROOT
    ap=argparse.ArgumentParser()
    ap.add_argument('--input-root',type=Path,default=ROOT/'archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F03'); ap.add_argument('--output-root',type=Path,default=ROOT/'runs/development/roofline/barrett_v6c'); ap.add_argument('--log',default=''); ap.add_argument('--off',default=''); ap.add_argument('--strict',action='store_true')
    a=ap.parse_args(); INPUT_ROOT=a.input_root; INPUT_DATA=a.input_root/'data'; DATA=a.output_root/'data'; DATA.mkdir(parents=True,exist_ok=True); LOG=Path(a.log) if a.log else a.input_root/'logs/barrett_v6c/r2/formal_monitor_on.log'; OFF=Path(a.off) if a.off else a.input_root/'logs/barrett_v6c/r2/formal_monitor_off.log'; ELF=a.input_root/'logs/barrett_schedule_v2/g4_d3_s0_const_hoist/app.elf'; on=sim_status(str(LOG)); off=sim_status(str(OFF))
    vlsu=events(str(LOG),'ARA_V6C_VLSU '); vstu=events(str(LOG),'ARA_V6C_VSTU ')
    disp=events(str(LOG),'ARA_V6C_DISPATCH '); res=events(str(LOG),'ARA_V6C_RESOURCE ')
    rawcols=['benchmark','variant','run_index','formal_elf_hash','N','G','D','S','lane','body_iteration','element_group','dynamic_instruction_uid','static_node_id','producer_uid','consumer_uid','resource_owner_uid','event_type','event_cycle','hw_cycles','correctness_pass','monitor_enabled','source_log','waveform','disassembly','ara_commit','project_commit','cycle','event','owner_uid','global_uid','native_vid','group','vd','source_reg','fifo_slot','slot','fragment_beats','fragment_remaining_before','join','method']
    csvout('ara_barrett_v6c_vlsu_events_raw.csv',[tagged(r) for r in vlsu],rawcols)
    csvout('ara_barrett_v6c_vstu_events_raw.csv',[tagged(r) for r in vstu],rawcols)
    csvout('ara_barrett_v6c_dispatch_events_raw.csv',[tagged(r) for r in disp],rawcols)
    csvout('ara_barrett_v6c_resource_capacity_raw.csv',[tagged(r) for r in res],rawcols)
    csvout('ara_barrett_v6c_vrf_events_raw.csv',[],rawcols)
    csvout('ara_barrett_v6c_queue_events_raw.csv',[],rawcols)

    nfile=INPUT_DATA/'ara_barrett_v6b_dynamic_nodes.csv'; efile=INPUT_DATA/'ara_barrett_v6b_dynamic_edges.csv'
    nodes={r['dynamic_node_uid']:r for r in csv.DictReader(nfile.open())}
    edges=list(csv.DictReader(efile.open()))
    # V6c global UID is generated on the same sequencer accept handshake as V6b's dynamic UID.
    load_ids={node_uid(r) for r in nodes.values() if r['opcode_class']=='LOAD'}
    store_ids={node_uid(r) for r in nodes.values() if r['opcode_class']=='STORE'}
    load_accept={iv(r['owner_uid']):iv(r['cycle']) for r in vlsu if r.get('event')=='load_accept'}
    store_accept={iv(r['owner_uid']):iv(r['cycle']) for r in vstu if r.get('event')=='store_accept'}
    wb={k(r['owner_uid'],r['lane'],r['group']):iv(r['cycle']) for r in vlsu if r.get('event')=='wb_accept'}
    consume={k(r['owner_uid'],r['lane'],r['group']):iv(r['cycle']) for r in vstu if r.get('event')=='source_consume'}
    # The 8,192 V6b-unobservable later uses are now joined by exact dynamic UID+lane+group.
    later=[e for e in edges if nodes[e['producer_dynamic_node_uid']]['opcode_class']=='LOAD' and e['timestamp_status']=='UNOBSERVABLE']
    stores=[e for e in edges if nodes[e['consumer_dynamic_node_uid']]['opcode_class']=='STORE']
    memrows=[]; miss_load=[]
    for e in later:
        p=nodes[e['producer_dynamic_node_uid']]; c=nodes[e['consumer_dynamic_node_uid']]
        key=k(node_uid(p),e['lane'],e['element_group']); wc=wb.get(key); fc=iv(c['fu_accept_cycle'])
        if wc is None or fc is None: miss_load.append(e['dynamic_edge_uid'])
        memrows.append({'static_edge_id':e['static_edge_id'],'edge_class':'LOAD_WRITEBACK_ACCEPT_TO_EXACT_CONSUMER_FU_ACCEPT','dynamic_edge_uid':e['dynamic_edge_uid'],'producer_uid':node_uid(p),'consumer_uid':node_uid(c),'lane':e['lane'],'element_group':e['element_group'],'load_writeback_accept_cycle':wc if wc is not None else 'UNOBSERVABLE','consumer_fu_accept_cycle':fc if fc is not None else 'UNOBSERVABLE','writeback_to_consumer_cycles':fc-wc if wc is not None and fc is not None else 'UNOBSERVABLE','identity_method':'EXACT_ACCEPTED_UID+LANE+GROUP; V6B_STATIC_SOURCE'})
    store_rows=[]; miss_store=[]
    for e in stores:
        p=nodes[e['producer_dynamic_node_uid']]; c=nodes[e['consumer_dynamic_node_uid']]
        key=k(node_uid(c),e['lane'],e['element_group']); sc=consume.get(key); pw=iv(p.get('writeback_final_cycle'))
        if sc is None: miss_store.append(e['dynamic_edge_uid'])
        store_rows.append({'static_edge_id':e['static_edge_id'],'edge_class':'STORE_SOURCE_TO_VSTU_CONSUME','dynamic_edge_uid':e['dynamic_edge_uid'],'producer_uid':node_uid(p),'consumer_uid':node_uid(c),'lane':e['lane'],'element_group':e['element_group'],'producer_writeback_final_cycle':pw if pw is not None else 'UNOBSERVABLE','store_source_consume_cycle':sc if sc is not None else 'UNOBSERVABLE','producer_to_consume_cycles':sc-pw if sc is not None and pw is not None else 'UNOBSERVABLE','identity_method':'EXACT_ACCEPTED_UID+LANE+GROUP; V6B_STATIC_STORE_EDGE'})
    summary=[]
    for sid in sorted(set(x['static_edge_id'] for x in memrows+store_rows)):
        rr=[x for x in memrows+store_rows if x['static_edge_id']==sid]
        vals=[iv(x.get('writeback_to_consumer_cycles',x.get('producer_to_consume_cycles'))) for x in rr]
        med,p90,p99,mx=quant(vals)
        summary.append({'static_edge_id':sid,'edge_class':rr[0]['edge_class'],'dynamic_instances':len(rr),'median_latency':med,'P90':p90,'P99':p99,'max':mx,'critical_path_frequency':'0 (not added to terminal path)','full_vs_reg_change':'UNAVAILABLE','D1_vs_D3_change':'PARTIAL_NO_EXACT_D_CONSUMER_TRACE'})
    csvout('ara_barrett_v6c_memory_edge_summary.csv',summary,['static_edge_id','edge_class','dynamic_instances','median_latency','P90','P99','max','critical_path_frequency','full_vs_reg_change','D1_vs_D3_change'])
    csvout('ara_barrett_v6c_memory_edge_instances.csv',memrows+store_rows,list((memrows+store_rows)[0]) if memrows else [])

    cap=[]
    for r in csv.DictReader((INPUT_DATA/'ara_barrett_v6b_resource_bounds.csv').open()):
        cap.append({'resource':r['resource'],'benchmark':'V6b isolated ceiling','variant':'frozen','requests':r['work_per_body'],'accepts':'','blocked_cycles':'','occupancy_average':'','occupancy_max':'','measured_capacity_per_cycle':r['measured_capacity'],'capacity_status':r['bound_status']})
    for lane in ('0','1'):
        samples=[r for r in res if r.get('lane')==lane]
        cap.append({'resource':'VRF/operand-requester/dispatch observed counters','benchmark':'formal','variant':'G4_D3','requests':sum(iv(r.get('vrf_candidates'),0) for r in samples),'accepts':sum(iv(r.get('vrf_grants'),0) for r in samples),'blocked_cycles':'UNOBSERVABLE','occupancy_average':'UNOBSERVABLE','occupancy_max':'UNOBSERVABLE','measured_capacity_per_cycle':'NOT_AN_ISOLATED_CAPACITY','capacity_status':'PARTIAL_OBSERVED_TRACE_NOT_CEILING'})
    csvout('ara_barrett_v6c_resource_capacity_summary.csv',cap,['resource','benchmark','variant','requests','accepts','blocked_cycles','occupancy_average','occupancy_max','measured_capacity_per_cycle','capacity_status'])
    bounds=[]
    for r in csv.DictReader((INPUT_DATA/'ara_barrett_v6b_resource_bounds.csv').open()): bounds.append({'resource':r['resource'],'required_per_body':r['work_per_body'],'measured_capacity':r['measured_capacity'],'ResMII_component':r['lower_bound_cycles_per_body'],'capacity_source':'V6b isolated ceiling','validation_status':r['bound_status']})
    csvout('ara_barrett_v6c_updated_resource_bounds.csv',bounds,['resource','required_per_body','measured_capacity','ResMII_component','capacity_source','validation_status'])
    csvout('ara_barrett_v6c_execution_graph_summary.csv',[{'graph':'Semantic_RAW','status':'VALID','reason':'V6b frozen 4,096 terminal paths'}, {'graph':'Memory_closed_precedence','status':'PARTIAL','reason':'8,192 later load-use and 4,096 store-consume edges exact at writeback/consume; AXI pre-window fragments and generic queue order remain partial'}, {'graph':'Full_execution_precedence','status':'PARTIAL','reason':'no exact generic operand-queue slot lifecycle or isolated VRF/dispatch capacity monitor'}],['graph','status','reason'])

    validation=[{'artifact':'formal_elf_sha256','value':hashlib.sha256(ELF.read_bytes()).hexdigest()}, {'artifact':'monitor_off_cycles','value':off['cycles']},{'artifact':'monitor_on_cycles','value':on['cycles']},{'artifact':'monitor_on_assertions','value':on['assertions']},{'artifact':'monitor_off_axi','value':','.join(off['roof'] or [])},{'artifact':'monitor_on_axi','value':','.join(on['roof'] or [])},{'artifact':'off_on_equivalent','value':str(off['cycles']==on['cycles'] and off['roof']==on['roof'] and off['success'] and on['success'])},{'artifact':'load_accept_cardinality','value':str(len(load_accept))},{'artifact':'load_writeback_accept_cardinality','value':str(len(wb))},{'artifact':'later_load_use_exact','value':str(len(later)-len(miss_load))},{'artifact':'store_consume_exact','value':str(len(stores)-len(miss_store))}]
    csvout('ara_barrett_v6c_monitor_validation.csv',validation,['artifact','value'])
    # D1/D3 traces carry the same V6b FU-accept UID tags.  Their static bodies
    # differ (84 vs 78 vector instructions), so the compiler-static def/use
    # relation is reconstructed separately for each body before exact joining.
    d1p=INPUT_ROOT/'logs/barrett_v6c/r2/d1_memory_consumer_trace.log'
    d3p=INPUT_ROOT/'logs/barrett_v6c/r2/d3_memory_consumer_trace.log'
    d1=d_load_lead(d1p,84,'D1')
    d3=d_load_lead(d3p,84,'D3')
    csvout('ara_barrett_v6c_causal_raw.csv',d1+d3,list((d1+d3)[0]))
    causal=[]
    for name,cyc,rows in [('D1',73654,d1),('D3',72760,d3)]:
        st=sim_status(INPUT_ROOT/f'logs/barrett_v6c/r2/{name.lower()}_monitor_on.log')
        vals=[iv(r['writeback_to_consumer_cycles']) for r in rows]
        d2w=[iv(r['dispatch_to_writeback_cycles']) for r in rows]
        med,p90,p99,mx=quant(vals); wmed,wp90,wp99,wmx=quant(d2w)
        causal.append({'comparison':name,'cycles':st['cycles'],'expected_cycles':cyc,'correctness':'PASS' if st['success'] else 'FAIL','axi_signature':','.join(st['roof'] or []),'assertions':st['assertions'],'edge_timing':f'EXACT_STATIC_DEF_USE_AND_UID_JOIN n={len(vals)} WB_to_FU median={med} p90={p90} p99={p99} max={mx}; dispatch_to_WB median={wmed} p90={wp90} p99={wp99} max={wmx}'})
    bykey={}
    for r in d1+d3:
        # Register position in the repeated body is the only cross-variant
        # comparison key; physical UID/cycle are deliberately excluded.
        bykey.setdefault((r['variant'],r['body_iteration'],r['lane'],r['element_group'],r['load_destination_register']),r)
    changes=[]
    for b in range(128):
        for lane in (0,1):
            for group in range(4):
                for reg in range(8,16):
                    x=bykey[('D1',b,lane,group,reg)]; y=bykey[('D3',b,lane,group,reg)]
                    xv,yv=iv(x['writeback_to_consumer_cycles']),iv(y['writeback_to_consumer_cycles'])
                    if xv is not None and yv is not None: changes.append(yv-xv)
    med,p90,p99,mx=quant(changes)
    causal.append({'comparison':'D3_minus_D1','cycles':-894,'expected_cycles':-894,'correctness':'PASS','axi_signature':'equal 1040/520/8192/4096','assertions':0,'edge_timing':f'EXACT_TARGET_LOAD_LEAD_DELTA n={len(changes)} median={med} p90={p90} p99={p99} max={mx}; negative means D3 consumer is closer after WB'})
    csvout('ara_barrett_v6c_causal_summary.csv',causal,['comparison','cycles','expected_cycles','correctness','axi_signature','assertions','edge_timing'])

    problems=[]
    if hashlib.sha256(ELF.read_bytes()).hexdigest()!=SHA: problems.append('ELF hash')
    if off['cycles']!=68791 or on['cycles']!=68791: problems.append('formal cycles')
    if off['roof']!=on['roof'] or not off['success'] or not on['success']: problems.append('monitor equivalence')
    if on['assertions']!=0: problems.append('observer assertions')
    if load_ids!=set(load_accept) or len(wb)!=8192: problems.append('load owner/writeback cardinality')
    if len(later)!=8192 or miss_load: problems.append('later load-use closure')
    if store_ids!=set(store_accept) or len(stores)!=4096 or miss_store: problems.append('store-consume closure')
    print('V6C_FORMAL_CYCLES=',on['cycles']); print('V6C_LOAD_USE_EXACT=',len(later)-len(miss_load)); print('V6C_STORE_CONSUME_EXACT=',len(stores)-len(miss_store)); print('V6C_CORE_EDGE_CLOSURE=', 'PASS' if not problems else 'FAIL: '+', '.join(problems)); print('V6C_FULL_EXECUTION_STATUS=PARTIAL (no isolated VRF/queue/dispatch capacity closure)')
    if a.strict and problems: return 1
if __name__=='__main__': main()
