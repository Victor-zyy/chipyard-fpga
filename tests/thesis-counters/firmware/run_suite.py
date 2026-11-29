#!/usr/bin/env python3
"""EDA-only runner for full-SoC tests. No rebuilding, retries, or waveform dump."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import time
from analyze import validate,compare

def sha(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024),b''):h.update(chunk)
    return h.hexdigest()

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--chipyard',required=True,type=Path)
    ap.add_argument('--sim',required=True,type=Path)
    choice=ap.add_mutually_exclusive_group();choice.add_argument('--suite',choices=['calibration','quick','extended','all'])
    choice.add_argument('--test',help='exact test name from manifest.json')
    ap.add_argument('--seed',type=int,default=1);ap.add_argument('--max-cycles',type=int,default=1000000000)
    ap.add_argument('--wall-timeout',type=int,default=3600);ap.add_argument('--heartbeat',type=int,default=60)
    ap.add_argument('--no-dramsim',action='store_true');ap.add_argument('--out',required=True,type=Path)
    a=ap.parse_args();root=Path(__file__).resolve().parent;repo=a.chipyard.resolve();sim=a.sim.resolve()
    assert sim.is_file() and os.access(sim,os.X_OK),'simulator executable missing'
    assert min(a.seed,a.max_cycles,a.wall_timeout,a.heartbeat)>0
    for line in (root/'SHA256SUMS').read_text().splitlines():
        digest,rel=line.split('  ',1);p=(root/rel).resolve()
        assert p.is_relative_to(root) and sha(p)==digest,rel
    manifest=json.loads((root/'manifest.json').read_text());tests=manifest['tests']
    if a.test:
        tests=[t for t in tests if t['test']==a.test];assert len(tests)==1,'unknown test name'
    else:
        suite=a.suite or 'calibration'
        quick={'calibration','silu','gather_tail','conv_small'}
        tests=[t for t in tests if suite=='all' or
            (suite=='calibration' and t['workload']=='calibration') or
            (suite=='quick' and t['workload'] in quick) or
            (suite=='extended' and t['workload'] not in quick)]
    ini=repo/'generators/testchipip/src/main/resources/dramsim2_ini'
    assert a.no_dramsim or ini.is_dir(),'DRAMSim ini directory missing'
    out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
    meta=dict(bundle=str(root),config=manifest['config'],simulator=str(sim),simulator_sha256=sha(sim),
        seed=a.seed,dramsim=not a.no_dramsim,requested_tests=[t['test'] for t in tests],
        max_cycles=a.max_cycles,wall_timeout=a.wall_timeout,results=[],
        scope='full Rocket/Gemmini RTL, baremetal satp=bare, not Linux/HugeTLB')
    failure=False
    for test in tests:
        name=test['test'];elf=root/test['elf'];work=out/name;work.mkdir();log=out/(name+'.log')
        # TestDriver gates Chisel printf with verbose && !reset. Enable it so
        # the end-of-window RTL snapshots reach the captured simulator log.
        cmd=[str(sim),'+permissive','+verbose',f'+max-cycles={a.max_cycles}',f'+verilator+seed+{a.seed}']
        if not a.no_dramsim:cmd+=['+dramsim',f'+dramsim_ini_dir={ini}']
        cmd+=[f'+loadmem={elf}','+permissive-off',str(elf)]
        (out/(name+'.command.txt')).write_text(shlex.join(cmd)+'\n')
        print('RUN',name,'log='+str(log),flush=True)
        start=time.monotonic();timed_out=False
        with log.open('w') as f:
            proc=subprocess.Popen(cmd,cwd=work,stdin=subprocess.DEVNULL,stdout=f,stderr=subprocess.STDOUT)
            try:
                while proc.poll() is None:
                    elapsed=time.monotonic()-start
                    if elapsed>=a.wall_timeout:
                        timed_out=True;proc.kill();proc.wait();break
                    try:proc.wait(timeout=min(a.heartbeat,a.wall_timeout-elapsed))
                    except subprocess.TimeoutExpired:
                        tail=log.read_bytes()[-8192:].decode(errors='replace')
                        markers=[l for l in tail.splitlines() if 'THESIS_' in l]
                        print('RUNNING',name,f'host_elapsed_s={time.monotonic()-start:.1f}',
                            'last='+str(markers[-1] if markers else 'no guest marker yet'),flush=True)
            finally:
                if proc.poll() is None:proc.kill();proc.wait()
        text=log.read_text(errors='replace');windows={};error=None
        try:
            assert not timed_out,'host wall timeout; does not prove RTL deadlock'
            assert proc.returncode==0,'simulator return code '+str(proc.returncode)
            windows=validate(text,test,manifest['workloads'][test['workload']])
            status='PASS'
        except (AssertionError,KeyError,ValueError) as exc:
            status='FAIL';error=str(exc);failure=True
        row=dict(test=name,workload=test['workload'],mode=test['mode'],status=status,error=error,
            elapsed_host_s=time.monotonic()-start,returncode=proc.returncode,timed_out=timed_out,
            log_sha256=sha(log),windows={str(k):v for k,v in windows.items()})
        meta['results'].append(row)
        (out/'summary.json').write_text(json.dumps(meta,indent=2)+'\n')
        print(status,name,error or '',flush=True)
        if failure:break
    if not failure:
        analysis=dict(status='PASS',comparisons=compare(meta['results'],manifest),
            note='Only simulated cycle counts are performance results; host wall seconds describe simulation cost.')
        (out/'analysis.json').write_text(json.dumps(analysis,indent=2)+'\n')
    print('THESIS_SUITE_END status='+('FAIL' if failure else 'PASS'),flush=True)
    return int(failure)
if __name__=='__main__':raise SystemExit(main())
