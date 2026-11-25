#!/usr/bin/env python3
import argparse
import hashlib
import json
from pathlib import Path
import os
import shutil
import subprocess

base = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description="Check a frozen recipe; --build explicitly compiles it.")
ap.add_argument('--build', action='store_true')
args = ap.parse_args()
recipe = json.loads((base / 'recipe.json').read_text())
for rel, expected in recipe['source_sha256'].items():
    p = base / rel
    if hashlib.sha256(p.read_bytes()).hexdigest() != expected:
        raise SystemExit('source identity mismatch: ' + rel)
commands = [[str(base / arg[len('@BUNDLE@/'):]) if arg.startswith('@BUNDLE@/')
             else arg for arg in command] for command in recipe['commands']]
for compiler in sorted({c[0] for c in commands}):
    if shutil.which(compiler) is None:
        raise SystemExit('compiler unavailable: ' + compiler)
for command in commands:
    for arg in command:
        if arg.startswith('--sysroot=') and not Path(arg.split('=', 1)[1]).is_dir():
            raise SystemExit('sysroot unavailable: ' + arg)
        if arg.startswith('-L/') and not Path(arg[2:]).is_dir():
            raise SystemExit('link search directory unavailable: ' + arg)
print(json.dumps({'static_check': 'PASS', 'source_files': len(recipe['source_sha256']),
                  'commands': len(commands), 'compiled': False,
                  'toolchain_byte_identity': 'NOT_PROVEN'}, sort_keys=True))
if args.build:
    usage = os.statvfs('/')
    used = (usage.f_blocks - usage.f_bfree) * usage.f_frsize
    if 'microsoft' in Path('/proc/sys/kernel/osrelease').read_text().lower() and used + 128 * 1024**2 > 200 * 1024**3:
        raise SystemExit('whole-WSL storage cap: insufficient 128 MiB build budget')
    build = base / 'build'
    if build.exists():
        raise SystemExit('preserve existing build; export a fresh bundle directory')
    build.mkdir()
    logs = base / 'logs'
    logs.mkdir(exist_ok=True)
    for index, command in enumerate(commands):
        with (logs / ('build-%02d.log' % index)).open('w') as log:
            subprocess.run(command, cwd=base, stdout=log, stderr=subprocess.STDOUT, check=True)
    results = {name: hashlib.sha256((build / name).read_bytes()).hexdigest()
               for name in ('allopt', 'oracle')}
    (base / 'rebuilt_identity.json').write_text(json.dumps({
        'compiled': True, 'sha256': results, 'functional_validation': 'NOT_RUN',
        'performance_measurement': 'NOT_RUN',
        'toolchain_byte_identity': 'NOT_PROVEN'}, indent=2) + '\n')
