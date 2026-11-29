#!/usr/bin/env python3
"""Rebuild frozen sources/assets on EDA into a NEW bundle, without NumPy/model files."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def seal(root):
    files=sorted(p for p in root.rglob('*') if p.is_file() and p.name!='SHA256SUMS'
        and '__pycache__' not in p.parts and p.suffix!='.pyc')
    (root/'SHA256SUMS').write_text(''.join(sha(p)+'  '+str(p.relative_to(root))+'\n' for p in files))

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--cc',required=True);ap.add_argument('--out',required=True,type=Path)
    a=ap.parse_args();root=Path(__file__).resolve().parent;out=a.out.resolve()
    assert not out.exists(),'output must be new'
    for line in (root/'SHA256SUMS').read_text().splitlines():
        digest,rel=line.split('  ',1);p=(root/rel).resolve()
        assert p.is_relative_to(root) and sha(p)==digest,rel
    shutil.copytree(root,out,ignore=shutil.ignore_patterns('elf','logs','__pycache__','*.pyc','*.o','*.text','SHA256SUMS'))
    (out/'elf').mkdir();(out/'logs').mkdir()
    manifest=json.loads((out/'manifest.json').read_text());commands=[]
    def run(cmd,name):
        commands.append(cmd);r=subprocess.run(cmd,cwd=out,capture_output=True,text=True)
        (out/'logs'/name).write_text(r.stdout+r.stderr)
        if r.returncode:raise RuntimeError(name+'\n'+r.stdout+r.stderr)
    cc=a.cc;objcopy=cc.replace('gcc','objcopy')
    common=['-O2','-g','-march=rv64gc','-mabi=lp64d','-mcmodel=medany','-Iruntime']
    run([cc,*common,'-c','runtime/crt.S','-o','runtime/crt.o'],'crt.log')
    for workload in manifest['workloads']:
        work='sources/'+workload
        print('REBUILD',workload,flush=True)
        run([cc,*common,'-c',work+'/assets.S','-o',work+'/assets.o'],workload+'.assets.log')
        flags=[*common,'-std=gnu11','-fno-fast-math','-fno-common','-fno-builtin-printf',
            '-fno-tree-loop-distribute-patterns','-DBAREMETAL=1','-DPREALLOCATE=1','-DMULTITHREAD=1',
            '-Isdk','-I'+work,'-include','sdk/include/gemmini_params.h']
        run([cc,*flags,'-c','sources/firmware.c','-o',work+'/firmware.o'],workload+'.firmware.log')
        texts=[]
        for t in manifest['tests']:
            if t['workload']!=workload:continue
            mode=t['mode'];elf=t['elf']
            run([cc,*common,'-c',work+'/'+mode+'.c','-o',work+'/'+mode+'.o'],t['test']+'.selection.log')
            run([cc,*flags,'-nostdlib','-nostartfiles','-static','-T','runtime/test.ld',work+'/firmware.o',
                work+'/'+mode+'.o',work+'/assets.o','runtime/syscalls.c','runtime/crt.o','-lgcc','-lm','-o',elf],t['test']+'.link.log')
            text=work+'/'+mode+'.text'
            run([objcopy,'--dump-section','.text='+text,elf],t['test']+'.text.log')
            t['elf_sha256']=sha(out/elf);t['text_sha256']=sha(out/text);texts.append(t['text_sha256'])
        assert len(set(texts))==1,('different mode code',workload)
    manifest.update(compiler=subprocess.check_output([cc,'--version'],text=True).splitlines()[0],
        commands=commands,rebuilt_from=str(root),verilator_executed=False,board_executed=False)
    (out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');seal(out)
    print('THESIS_REBUILD_END status=PASS tests='+str(len(manifest['tests']))+' no_simulator_execution=1')
if __name__=='__main__':main()
