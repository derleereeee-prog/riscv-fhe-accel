"""Measure three verified MNIST layer fixtures with the frozen paper configuration."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/gem5'))
from measurement_system import hardware, sha


def fields(path):
    return dict(re.findall(r'^([a-zA-Z_][a-zA-Z_0-9]*)=([^\r\n]+)$', path.read_text(), re.M))


def require(condition, message):
    if not condition:
        raise ValueError(message)


CHECKS = ('ALL_DECODED_COEFFICIENTS', 'EXACT_SEAL_CIPHERTEXT', 'PLAN_OBSERVED_COUNTS')


def accept_measurement(directory, expected_hw, verified, i, args, fixture):
    stats = (directory/'stats.txt').read_text()
    require('End Simulation Statistics' in stats and re.search(r'^simTicks\s+[1-9]', stats, re.M), 'incomplete final statistics')
    require(hardware(directory/'config.ini') == expected_hw, 'hardware differs')
    v = fields(directory/'console.log')
    require(all(v[k]=='PASS' for k in CHECKS) and v['MODE']=='measure', 'guest checks')
    for k in ('rows','columns','N','OUTPUT_FINGERPRINT','ALLOPT_BACKEND','keySwitches','rowProducts'):
        require(v[k]==verified[k], k)
    costs = {k:int(v[k]) for k in ('onlineCycles','rowCycles','extractionCycles','packingCycles','otherCycles')}
    require(sum(list(costs.values())[1:])==costs['onlineCycles'], 'phase sum')
    result = dict(layer=i, cycles=costs, key_switches=int(v['keySwitches']), row_products=int(v['rowProducts']),
                  command=args, host_exit=0, hashes={p.name:sha(p) for p in [directory/'console.log', directory/'config.ini',directory/'stats.txt',fixture]})
    (directory/'accepted.json').write_text(json.dumps(result,indent=2)+'\n')
    return result


def main(out, results_dir, layer):
    baseline = json.loads((ROOT/'worklog/CHAM_ALLOPT_N4096_PERFORMANCE_20261012_MANIFEST.json').read_text())
    cmd = baseline['final_result']['command']
    reference_hashes = baseline['plan']['sha256']
    for path in [cmd[0], cmd[3], cmd[10], *[str(Path(cmd[3]).with_name(f)) for f in ('caches.py','func_units.py')]]:
        require(sha(path) == reference_hashes[path], path)
    expected_hw = hardware(Path(cmd[2])/'config.ini')
    require(shutil.disk_usage('/').used + 1024**3 <= 200*1024**3, 'WSL storage limit')
    shapes = [(64, 784), (64, 64), (10, 64)]
    verified = []
    selected = [layer] if layer else [1, 2, 3]
    manifest = json.loads((ROOT/'worklog/MNIST_THREE_LAYER_VALIDATION_20261118.json').read_text())
    for i, (rows, cols) in enumerate(shapes, 1):
        for name in (f'L{i}.bin', f'L{i}-verify.log'):
            fixture_path = out / name
            path_key = str(fixture_path.relative_to(ROOT))
            require(sha(fixture_path) == manifest['sha256'][path_key], path_key)
        v = fields(out/f'L{i}-verify.log')
        require(all(v[k]=='PASS' for k in (*CHECKS, 'REPEAT_IMMUTABLE_PREPARED', 'ALLOPT_NODE_ORACLE')), f'L{i} verification')
        require((int(v['rows']), int(v['columns'])) == (rows, cols), 'shape')
        verified.append(v)

    def measure(i):
        directory = results_dir/f'L{i}-gem5'
        directory.mkdir()
        args = cmd.copy()
        args[2], args[11] = str(directory), str(out/f'L{i}.bin')
        with (directory/'console.log').open('w') as log:
            subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
        return accept_measurement(directory, expected_hw, verified[i-1], i, args, out/f'L{i}.bin')

    results_dir.mkdir(parents=True, exist_ok=True)
    results = [measure(i) for i in selected]
    (results_dir/'cycles.json').write_text(json.dumps(results,indent=2)+'\n')
    if layer:
        return
    os.environ['MPLCONFIGDIR'] = str(out/'plot-config')
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(figsize=(6,3.4), layout='constrained')
    bottom = [0.] * 3
    for label,k in [('Row products and reduction','rowCycles'),('Extraction','extractionCycles'),('Packing','packingCycles'),('Other','otherCycles')]:
        heights = [r['cycles'][k]/1e6 for r in results]
        ax.bar(['64 × 784','64 × 64','10 × 64'], heights, bottom=bottom, label=label)
        bottom = [a+b for a,b in zip(bottom,heights)]
    ax.set(ylabel='Online HMVP cycles (millions)', xlabel='MNIST layer matrix (outputs × inputs)')
    ax.legend(frameon=False, fontsize=8)
    fig.savefig(results_dir/'layer-cycles.pdf')


if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('directory', type=Path)
    parser.add_argument('--results-dir', type=Path)
    parser.add_argument('--layer', type=int, choices=(1, 2, 3))
    args = parser.parse_args()
    out = args.directory.resolve()
    main(out, args.results_dir.resolve() if args.results_dir else out, args.layer)
