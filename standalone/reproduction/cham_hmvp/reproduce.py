#!/usr/bin/env python3
import argparse, hashlib, json, os, subprocess, sys
from pathlib import Path
base=Path(__file__).resolve().parent
ap=argparse.ArgumentParser();ap.add_argument('--check-only',action='store_true');ap.add_argument('--assets',type=Path,required=True);args=ap.parse_args()
manifest=json.loads((base/'MANIFEST.json').read_text())
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
for name,expected in manifest['files_sha256'].items():
    if sha((args.assets if name=='inputs/fixture.bin' else base)/name)!=expected:raise SystemExit('asset mismatch: '+name)
if args.check_only:
    print('ARTIFACT_STATIC_CHECK=PASS');sys.exit(0)
v=os.statvfs('/');used=(v.f_blocks-v.f_bfree)*v.f_frsize
if 'microsoft' in Path('/proc/sys/kernel/osrelease').read_text().lower() and used+128*1024**2>200*1024**3:raise SystemExit('200 GiB storage cap; need 128 MiB additional budget')
validation=base/'validation';validation.mkdir(exist_ok=True)
result=validation/'result.json'
if result.exists():
    previous=json.loads(result.read_text())
    if previous.get('state')=='PASS' and all((base/n).is_file() and sha(base/n)==h for n,h in previous['binary_sha256'].items()):
        print('ARTIFACT_FUNCTIONAL=PASS (reused verified local results)');sys.exit(0)
    raise SystemExit('existing incomplete/different validation; preserve it and extract a fresh directory')
if not (base/'build').exists():subprocess.run([sys.executable,str(base/'rebuild.py'),'--build'],cwd=base,check=True)
else:
    identity=json.loads((base/'rebuilt_identity.json').read_text())
    for name,expected in identity['sha256'].items():
        if sha(base/'build'/name)!=expected:raise SystemExit('existing build identity mismatch')
records=[]
for phase in json.loads((base/'functional_phases.json').read_text()):
    cmd=[str(args.assets.resolve()/'inputs/fixture.bin') if x=='@ROOT@/inputs/fixture.bin' else x.replace('@ROOT@',str(base)) for x in phase['command']]
    log=validation/(phase['name']+'.log')
    with log.open('w') as f:p=subprocess.run(cmd,cwd=base,stdout=f,stderr=subprocess.STDOUT)
    text=log.read_text(errors='replace');ok=p.returncode==0 and all(x in text.splitlines() for x in phase.get('markers',[]))
    records.append({'phase':phase['name'],'exit_code':p.returncode,'pass':ok,'log_sha256':sha(log)})
    if not ok:
        result.write_text(json.dumps({'state':'FAIL','records':records},indent=2)+'\n');raise SystemExit('phase failed: '+phase['name'])
binaries=['build/allopt','build/oracle','validation/range','validation/sparse']
result.write_text(json.dumps({'state':'PASS','records':records,'binary_sha256':{x:sha(base/x) for x in binaries},'performance_measurement':False},indent=2)+'\n')
print('ARTIFACT_FUNCTIONAL=PASS')
