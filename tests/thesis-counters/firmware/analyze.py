#!/usr/bin/env python3
"""Validate counter logs against workload contracts; do not assume a speedup."""
import argparse
import json
from pathlib import Path
import re

OWNERS={'controller','execute','gather','acc_post','normal_read','normal_write',
        'gather_read','gather_write','loopconv','loopmatmul'}
METRIC=re.compile(r'THESIS_METRIC owner=(\w+) key=(\w+) id=\s*(\d+) value=\s*(\d+)')

def parse(text):
    windows={}
    for owner,key,tag,value in METRIC.findall(text):
        tag=int(tag);dest=windows.setdefault(tag,{}).setdefault(owner,{})
        assert key not in dest,('duplicate metric',tag,owner,key)
        dest[key]=int(value)
    for tag,owners in windows.items():
        assert set(owners)==OWNERS,('missing owners',tag,OWNERS-set(owners))
        cycles={m['cycles'] for m in owners.values()}
        assert len(cycles)==1 and next(iter(cycles))>0,('window clock/length mismatch',tag,cycles)
        assert len(re.findall(r'THESIS_WINDOW begin id=\s*'+str(tag)+r'\b',text))==1
        assert len(re.findall(r'THESIS_WINDOW end id=\s*'+str(tag)+r'\b',text))==1
    return windows

def validate(text,test,workload):
    assert not re.search(r'THESIS_(?:MISMATCH|GUARD_FAIL|TRAP|ASSERT)|Assertion failed|%Error|\*\*\* FAILED',text), 'RTL/firmware failure'
    expected=f'THESIS_TEST_END workload={test["workload"]} mode={test["mode_number"]} status=PASS'
    assert text.count(expected)==1,'missing firmware PASS'
    windows=parse(text)
    needed={0:{1,2},1:{9,10},2:{20},3:{30}}[test['kind']]
    assert set(windows)==needed,('wrong windows',set(windows),needed)
    # Requests/responses agree only for drained windows. Table-load windows
    # contain no DMA, and all data windows explicitly drain before closing.
    for tag,owners in windows.items():
        for path in ['normal_read','gather_read']:
            assert owners[path]['TL_requested_bytes']==owners[path]['TL_response_bytes'],('read response byte calibration',tag,path)
        for path in ['normal_write','gather_write']:
            assert owners[path]['TL_masked_bytes']==owners[path]['logical_bytes'],('write masks vs logical bytes',tag,path)
    if test['kind']==0:
        assert windows[1]['normal_read']['logical_bytes']==128
        assert windows[1]['normal_read']['TL_requested_bytes']==128
        assert windows[2]['normal_write']['logical_bytes']==128
        assert windows[2]['normal_write']['TL_masked_bytes']==128
    elif test['kind']==1:
        assert windows[9]['acc_post']['lut_write_chunks']==32
        w=windows[10];rows=workload['m'];fused=test['mode']=='fused_silu'
        assert w['normal_read']['logical_bytes']==rows*32*4
        assert w['normal_write']['logical_bytes']==rows*32*(1 if fused else 4)
        assert w['acc_post']['silu_input_rows']==(rows if fused else 0)
        assert w['acc_post']['scale_input_rows']==rows
        assert w['acc_post']['scale_output_rows']==rows
    elif test['kind']==2:
        w=windows[20];logical=workload['logical_gather_bytes'];dram=test['mode']=='dram'
        assert w['gather']['fragment_logical_bytes']==logical
        assert w['gather_read']['logical_bytes']==logical
        assert w['gather_write']['logical_bytes']==(logical if dram else 0)
        assert w['gather']['spad_commit_bytes']==(0 if dram else logical)
        assert w['controller']['loopmatmul_RUNs']==len(workload['jobs'])
        assert w['controller']['loopmatmul_A_nonnull_RUNs']==(len(workload['jobs']) if dram else 0)
        assert w['controller']['loopmatmul_B_nonnull_RUNs']==sum(j['reload'] for j in workload['jobs'])
        assert w['loopmatmul']['RUN_head_accepts']==len(workload['jobs'])
        digest=re.findall(r'THESIS_OUTPUT digest=([0-9a-f]+)',text)
        assert digest==[workload['digest']],'final output digest mismatch'
        assert w['gather']['array_inflight_overlap_cycles']<=w['gather']['active_cycles']
        assert w['gather']['spad_commit_and_array_input_cycles']<=w['gather']['spad_commit_fragments']
    elif test['kind']==3:
        w=windows[30];runs=workload['runs'];reuse=test['mode']=='conv_reuse'
        assert w['controller']['loopconv_RUNs']==runs
        assert w['loopconv']['RUN_head_accepts']==runs
        assert w['controller']['loopconv_B_nonnull_RUNs']==(1 if reuse else runs)
        # EX setup is outside the window. Norm+Store are two configs per
        # RUN in baseline, and two per layer in the hoisted/reuse modes.
        assert w['controller']['config_commands']==(2*runs if test['mode']=='conv_baseline' else 2)
    return windows

def compare(rows,manifest):
    groups={}
    for row in rows:
        if row['status']=='PASS':groups.setdefault(row['workload'],{})[row['mode']]=row['windows']
    result=[]
    for name,modes in groups.items():
        meta=manifest['workloads'][name];kind=meta['kind']
        pairs={1:[('cpu_silu','fused_silu',10)],2:[('dram','spad',20),('spad','serial',20),('serial','double',20)],
               3:[('conv_baseline','conv_hoisted',30),('conv_hoisted','conv_reuse',30)]}.get(kind,[])
        for before,after,tag in pairs:
            if before not in modes or after not in modes:continue
            a=modes[before][str(tag)];b=modes[after][str(tag)]
            ca=a['controller']['cycles'];cb=b['controller']['cycles']
            record=dict(workload=name,baseline=before,candidate=after,baseline_cycles=ca,candidate_cycles=cb,
                saved_cycles=ca-cb,reduction_pct=100*(ca-cb)/ca,
                claim_scope='given baremetal CPU, input/cache state, seed and memory model only')
            if kind==2:
                if (before,after)==('dram','spad'):
                    assert a['normal_read']['logical_bytes']-b['normal_read']['logical_bytes']==meta['logical_gather_bytes']
                if (before,after)==('serial','double'):
                    for owner,key in [('controller','accepted_commands'),('controller','config_commands'),
                        ('controller','loopmatmul_RUNs'),('normal_read','logical_bytes'),('normal_write','logical_bytes'),
                        ('gather_read','logical_bytes'),('gather','spad_commit_bytes')]:
                        assert a[owner][key]==b[owner][key],('serial/double work mismatch',owner,key)
                    record.update(overlap_inflight_cycles=b['gather']['array_inflight_overlap_cycles'],
                        simultaneous_commit_input_cycles=b['gather']['spad_commit_and_array_input_cycles'],
                        evidence_of_overlap=b['gather']['array_inflight_overlap_cycles']>0)
            result.append(record)
    return result

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--results',required=True,type=Path);a=ap.parse_args()
    summary=json.loads((a.results/'summary.json').read_text())
    manifest=json.loads((Path(summary['bundle'])/'manifest.json').read_text())
    byname={t['test']:t for t in manifest['tests']};rows=[]
    for row in summary['results']:
        test=byname[row['test']]
        assert row['status']=='PASS',row
        windows=validate((a.results/(row['test']+'.log')).read_text(errors='replace'),test,manifest['workloads'][test['workload']])
        rows.append({**row,'windows':{str(k):v for k,v in windows.items()}})
    out=dict(status='PASS',results=rows,comparisons=compare(rows,manifest),
        simulator_sha256=summary['simulator_sha256'],seed=summary['seed'],dramsim=summary['dramsim'],
        missing_baseline_is_not_a_speedup=True,no_board_measurements=True)
    (a.results/'analysis.json').write_text(json.dumps(out,indent=2)+'\n')
    print('THESIS_ANALYSIS_END status=PASS comparisons='+str(len(out['comparisons'])))
if __name__=='__main__':main()
