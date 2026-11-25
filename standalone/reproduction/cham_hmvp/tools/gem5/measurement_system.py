"""Single-source legacy24 configuration and actual hardware validation."""
import configparser
import hashlib
import json
import os
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[2]
CONFIG = Path(__file__).with_name('measurement_config.json')
_HASH_CACHE = {}
MODEL_FILES = ('main.py', 'caches.py', 'func_units.py')


def sha(path):
    path = Path(path)
    stat = path.stat()
    key = (str(path.resolve()), stat.st_ino, stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns)
    if key not in _HASH_CACHE:
        with path.open('rb') as stream:
            _HASH_CACHE[key] = hashlib.file_digest(stream, 'sha256').hexdigest()
    return _HASH_CACHE[key]


def system(root=None):
    root = Path(root or ROOT).resolve()
    policy = json.loads(CONFIG.read_text())
    binary = Path(policy['binary']).resolve()
    model = root / policy['model']
    if sha(binary) != policy['binary_sha256']:
        raise ValueError('simulator identity differs from measurement_config.json')
    require_model(model, policy)
    reference = CONFIG.parent / policy['hardware_reference']
    if sha(reference) != policy['hardware_sha256']:
        raise ValueError('hardware reference drift')
    return dict(policy=policy, binary=binary, model=model,
                launcher=root / 'tools/gem5/run_measurement.sh', config=CONFIG,
                reference=reference)


def require_model(path, policy=None):
    policy = policy or json.loads(CONFIG.read_text())
    path = Path(path).resolve()
    for name, digest in policy['model_sha256'].items():
        if sha(path / name) != digest:
            raise ValueError(f'unregistered model: {path / name}; derived model must be validated separately')
    return path


def model_directory(path=None, root=None):
    spec = system(root)
    return require_model(path, spec['policy']) if path else spec['model']


def snapshot_model(destination, root=None):
    spec = system(root)
    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=True)
    for name in MODEL_FILES:
        shutil.copyfile(spec['model'] / name, destination / name)
    return require_model(destination, spec['policy'])


def environment(model=None, root=None):
    spec = system(root)
    selected = require_model(model or spec['model'], spec['policy'])
    env = dict(os.environ)
    if env.get('GEM5_BIN') and Path(env['GEM5_BIN']).resolve() != spec['binary']:
        raise ValueError('unregistered GEM5_BIN override')
    if env.get('GEM5_MODEL_DIR'):
        require_model(env['GEM5_MODEL_DIR'], spec['policy'])
    env.update(GEM5_BIN=str(spec['binary']), GEM5_MODEL_DIR=str(selected))
    return env


def hardware(path):
    parser = configparser.ConfigParser(interpolation=None)
    parser.read(path)
    if not parser.sections():
        raise ValueError('missing actual config.ini')
    return {s: dict(parser[s]) for s in parser.sections()
            if not s.startswith('system.cpu.workload') and s != 'system.workload'}


def verify_hardware(path, vlen=512):
    spec = system()
    expected = json.loads(spec['reference'].read_text())
    if vlen not in spec['policy']['derivations']['vlen']:
        raise ValueError('unregistered VLEN')
    expected['system.cpu.isa']['vlen'] = str(vlen)
    actual = hardware(path)
    differences = [(s, k, expected.get(s, {}).get(k), actual.get(s, {}).get(k))
                   for s in sorted(set(expected) | set(actual))
                   for k in sorted(set(expected.get(s, {})) | set(actual.get(s, {})))
                   if expected.get(s, {}).get(k) != actual.get(s, {}).get(k)]
    if differences:
        raise ValueError(f'actual hardware mismatch: {differences[:12]}')
    cpu = actual['system.cpu']
    pool = cpu.get('fupool')
    if not pool or pool not in actual:
        raise ValueError('actual CPU FU connection missing')
    return dict(cpu_type=cpu['type'], cpu_count=1, vlen=vlen, effective_fu_pool=pool,
                hardware_sha256=hashlib.sha256(json.dumps(actual,sort_keys=True).encode()).hexdigest(),
                config_ini_sha256=sha(path), differences=[])


def validate_run(directory):
    directory = Path(directory)
    manifest = json.loads((directory / 'measurement_manifest.json').read_text())
    if manifest['state'] != 'COMPLETE' or manifest['exit_code'] != 0:
        raise ValueError('measurement system did not complete normally')
    for path, digest in manifest['identities'].items():
        if sha(path) != digest:
            preserved=directory.parent/'host_tool_snapshots'/digest
            if not preserved.is_file() or sha(preserved)!=digest:
                raise ValueError(f'measurement identity drift: {path}')
    for name, digest in manifest['outputs'].items():
        if sha(directory / name) != digest:
            raise ValueError(f'measurement output drift: {name}')
    return verify_hardware(directory / 'config.ini', manifest['requested']['vlen'])


def compare_runs(directories):
    """Require an actual same-platform/input/protocol group before computing ratios."""
    manifests=[]
    for directory in directories:
        validate_run(directory)
        manifests.append(json.loads((Path(directory)/'measurement_manifest.json').read_text()))
    for field in ('system','version','measurement_protocol','protocol','inputs'):
        values=[m.get(field) for m in manifests]
        if any(value!=values[0] for value in values[1:]):
            raise ValueError(f'comparison group mismatch: {field}')
    hashes=[m['actual']['hardware_sha256'] for m in manifests]
    if len(set(hashes))!=1:
        raise ValueError('comparison hardware mismatch')
    return manifests
