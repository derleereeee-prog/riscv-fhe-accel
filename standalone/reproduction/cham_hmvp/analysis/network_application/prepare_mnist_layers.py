"""Train a deterministic MNIST MLP and export one quantized reference trajectory.

Run with OPENBLAS_NUM_THREADS=1 and a directory containing the four MNIST gzip files.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path

import numpy as np


def load_split(directory, prefix):
    def read(name, offset, expected):
        data = (directory / f"{prefix}-{name}.gz").read_bytes()
        if hashlib.md5(data).hexdigest() != expected:
            raise ValueError(f"Unexpected MNIST file {prefix}-{name}")
        return np.frombuffer(gzip.decompress(data), np.uint8, offset=offset)
    hashes = {
        "train": ("f68b3c2dcbeaaa9fbdd348bbdeb94873", "d53e105ee54ea40749a09fcbcd1e9432"),
        "t10k": ("9fb629c4189551a2d022fa330f9573f3", "ec29112dd5afa0611ce80d1b7f02629c"),
    }[prefix]
    images = read("images-idx3-ubyte", 16, hashes[0]).reshape(-1, 784)
    return images.astype(np.float32) / 255, read("labels-idx1-ubyte", 8, hashes[1])


def forward(x, p):
    a = np.maximum(0, x @ p[0] + p[1])
    b = np.maximum(0, a @ p[2] + p[3])
    return a, b, b @ p[4] + p[5]


def train(x, y):
    rng = np.random.default_rng(20261008)
    order = rng.permutation(len(y))
    tr, val = order[5000:], order[:5000]
    p = []
    for k, m in [(784, 64), (64, 64), (64, 10)]:
        p.extend([(rng.standard_normal((k, m)) * (2/k)**0.5).astype('f'), np.zeros(m, 'f')])
    mom, var = [[np.zeros_like(v) for v in p] for _ in range(2)]
    step, best = 0, -1
    for epoch in range(12):
        ids = rng.permutation(tr)
        for start in range(0, len(ids), 128):
            idx = ids[start:start+128]
            batch = x[idx]
            a, b, z = forward(batch, p)
            d = np.exp(z-z.max(1, keepdims=True))
            d /= d.sum(1, keepdims=True)
            d[np.arange(len(idx)), y[idx]] -= 1
            d /= len(idx)
            db = (d @ p[4].T) * (b > 0)
            da = (db @ p[2].T) * (a > 0)
            step += 1
            grads = [batch.T @ da, da.sum(0), a.T @ db, db.sum(0), b.T @ d, d.sum(0)]
            for i, g in enumerate(grads):
                mom[i] *= .9
                mom[i] += .1*g
                var[i] *= .999
                var[i] += .001*g*g
                p[i] -= .001*(mom[i]/(1-.9**step))/(np.sqrt(var[i]/(1-.999**step))+1e-8)
        score = int((forward(x[val], p)[-1].argmax(1) == y[val]).sum())
        if score > best:
            best, best_epoch, frozen = score, epoch+1, [v.copy() for v in p]
    return frozen, best_epoch, best, val


def main(out):
    x, y = load_split(out, 'train')
    p, epoch, best, val = train(x, y)
    h1, h2, _ = forward(x[val], p)
    scales = [1/31, float(h1.max())/31, float(h2.max())/31]
    x, y = load_split(out, 't10k')
    float_correct = int((forward(x, p)[-1].argmax(1) == y).sum())
    q = np.rint(x/scales[0]).astype(np.int64)
    layers = []
    tensors = {f'p{i}': v for i, v in enumerate(p)}
    for i, sx in enumerate(scales):
        w = p[2*i]
        sw = float(np.max(np.abs(w))) / 31
        qw = np.rint(w/sw).astype(np.int64)
        qb = np.rint(p[2*i+1]/(sw*sx)).astype(np.int64)
        lo = int((31*np.minimum(qw, 0).sum(0)).min())
        hi = int((31*np.maximum(qw, 0).sum(0)).max())
        if lo < -(2**19) or hi >= 2**19:
            raise ValueError((lo, hi))
        z = q @ qw
        np.savetxt(out/f'L{i+1}.txt', np.r_[q[0], qw.T.ravel()], fmt='%d')
        np.savetxt(out/f'L{i+1}-expected.txt', z[0], fmt='%d')
        layers.append(dict(shape=list(qw.T.shape), bound=[lo,hi], weight_scale=sw, input_scale=sx))
        tensors[f'qw{i}'], tensors[f'qb{i}'] = qw, qb
        q = z + qb
        if i < 2:
            q = np.clip(np.rint(q*(sw*sx/scales[i+1])), 0, 31).astype(np.int64)
    np.savez(out/'model.npz', **tensors)
    result = dict(layers=layers, test_size=len(y), best_epoch=epoch, validation_correct=best,
                  float_correct=float_correct, integer_correct=int((q.argmax(1)==y).sum()),
                  sample_index=0, label=int(y[0]), prediction=int(q[0].argmax()), numpy=np.__version__)
    (out/'model.json').write_text(json.dumps(result, indent=2)+'\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('directory', type=Path)
    main(parser.parse_args().directory)
