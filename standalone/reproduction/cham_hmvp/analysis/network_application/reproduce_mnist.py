#!/usr/bin/env python3
"""Verify or run one MNIST layer from a relocated reproduction bundle."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess

from measure_mnist_layers import CHECKS, accept_measurement, fields, hardware, require, sha

BUNDLE = Path(__file__).resolve().parents[2]
GUEST_FLAGS = ['measure', 'fused', 'direct', '7', '0', '0', '0']
MODEL_FLAGS = ['--cpu-type', 'o3', '--vlen', '512', '--mem-size', '8GiB']


def run_logged(command, log):
    with log.open('x') as stream:
        subprocess.run(command, cwd=BUNDLE, stdout=stream, stderr=subprocess.STDOUT, check=True)


def main(args):
    manifest = json.loads((BUNDLE/'MNIST_MANIFEST.json').read_text())
    assets = args.assets.resolve()
    external = json.loads((BUNDLE/'ASSETS.json').read_text())['files_sha256']
    for name, digest in manifest['files_sha256'].items():
        path = (assets if name in external else BUNDLE)/name
        require(sha(path) == digest, f'Asset hash mismatch: {name}')
    print('MNIST_ASSET_CHECK=PASS', flush=True)
    if args.mode == 'check':
        return

    layer = args.layer
    fixture = assets/f'mnist/inputs/L{layer}.bin'
    reference = json.loads((BUNDLE/f'mnist/evidence/L{layer}-verify.json').read_text())
    elf = assets/'mnist/bin/allopt'
    out = args.output.resolve()
    usage = shutil.disk_usage(out.parent)
    require(usage.free >= 128*1024**2, 'Insufficient output storage')
    with Path('/proc/sys/kernel/osrelease').open() as stream:
        if 'microsoft' in stream.read().lower():
            require(shutil.disk_usage('/').used + 128*1024**2 <= 200*1024**3, 'WSL storage limit')
    out.mkdir()
    guest = [str(elf), str(fixture), *GUEST_FLAGS]
    run_logged([args.qemu, '-cpu', 'rv64,v=true,vlen=512', *guest], out/'qemu.log')
    actual = fields(out/'qemu.log')
    require(all(actual[k] == 'PASS' for k in CHECKS), 'QEMU correctness checks')
    for key in ('MODE', 'ALLOPT_BACKEND', 'N', 'rows', 'columns', 'OUTPUT_FINGERPRINT', 'keySwitches', 'rowProducts'):
        expected = 'measure' if key == 'MODE' else reference[key]
        require(actual[key] == expected, f'QEMU mismatch: {key}')
    require(sum(int(actual[k]) for k in ('rowCycles', 'extractionCycles', 'packingCycles', 'otherCycles'))
            == int(actual['onlineCycles']), 'QEMU timing phase sum')
    print('MNIST_QEMU_MEASURE_ENTRY=PASS', flush=True)
    if args.mode == 'qemu':
        return

    simulator = args.gem5.resolve()
    require(sha(simulator) == manifest['gem5_sha256'], 'Frozen gem5 binary hash mismatch')
    model = BUNDLE/'gem5/main.py'
    model_args = [*MODEL_FLAGS, *guest]
    expected_hw = json.loads((BUNDLE/'mnist/evidence/hardware.json').read_text())
    bootstrap = out/'instantiate.py'
    bootstrap.write_text(
        'import sys, runpy, m5\n'
        f'sys.path.insert(0, {str(model.parent)!r})\n'
        f'sys.argv = {[str(model), *model_args]!r}\n'
        'def stop_before_guest(*args, **kwargs):\n'
        '    print("CONFIG_PREFLIGHT_NO_GUEST=PASS", flush=True)\n'
        '    raise SystemExit(0)\n'
        'm5.simulate = stop_before_guest\n'
        f'runpy.run_path({str(model)!r}, run_name="__m5_main__")\n'
    )
    preflight = out/'preflight'
    run_logged([str(simulator), '-d', str(preflight), str(bootstrap)], out/'preflight.log')
    log = (out/'preflight.log').read_text()
    require('gem5 version 24.1.0.2' in log and 'CONFIG_PREFLIGHT_NO_GUEST=PASS' in log,
            'gem5 configuration preflight failed')
    require(hardware(preflight/'config.ini') == expected_hw, 'gem5 hardware differs from accepted baseline')
    print('MNIST_CONFIG_PREFLIGHT=PASS', flush=True)
    if args.mode == 'preflight':
        return

    directory = out/'measure'
    directory.mkdir()
    command = [str(simulator), '-d', str(directory), str(model), *model_args]
    run_logged(command, directory/'console.log')
    result = accept_measurement(directory, expected_hw, reference, layer, command, fixture)
    print(json.dumps(result['cycles']), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=['check', 'qemu', 'preflight', 'measure'])
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--layer', type=int, choices=[1, 2, 3])
    parser.add_argument('--output', type=Path)
    parser.add_argument('--gem5', type=Path)
    parser.add_argument('--qemu', default='qemu-riscv64-static')
    args = parser.parse_args()
    if args.mode != 'check' and (args.layer is None or args.output is None):
        parser.error('--layer and --output are required')
    if args.mode in ('preflight', 'measure') and args.gem5 is None:
        parser.error('--gem5 is required')
    main(args)
