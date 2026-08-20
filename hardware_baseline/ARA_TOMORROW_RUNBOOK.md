# Ara 明早统一启动说明

日期：2026-07-09

这份说明只做一件事：

> 明天如果按“硬件 baseline / Ara 主线”走，就从这里启动，不再误跑 gem5 workload batch。

---

## 1. 先做一次权限

在项目根目录执行：

```bash
chmod +x hardware_baseline/scripts/start_ara_batch.sh
chmod +x hardware_baseline/scripts/watch_ara_log.sh
```

---

## 2. 一键启动 Ara 主线

在项目根目录执行：

```bash
./hardware_baseline/scripts/start_ara_batch.sh
```

默认会做两件事：

1. 先 build 这些 app
2. 再起 Ara RTL 仿真

默认对象：

- `fhe_barrett`
- `fhe_ntt_bfly`
- `fhe_auto_precomp`
- `fhe_auto_2d`
- `fhe_barrett_gem5_like`
- `fhe_auto_precomp_gem5_like`
- `fhe_copy_layout`
- `fhe_moddown_step`
- `fhe_fastks_inner`

---

## 3. watcher 用法

启动完后，log 会写到：

```text
hardware_baseline/logs/ara_<时间戳>/
```

### 3.1 看 `fhe_barrett`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_barrett.log \
  "\\[hw-cycles\\]"
```

### 3.2 看 `fhe_ntt_bfly`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_ntt_bfly.log \
  "\\[hw-cycles\\]"
```

### 3.3 看 `fhe_auto_precomp`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_auto_precomp.log \
  "\\[hw-cycles\\]"
```

### 3.4 看 `fhe_barrett_gem5_like`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_barrett_gem5_like.log \
  "\\[hw-cycles\\]"
```

### 3.5 看 `fhe_auto_2d`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_auto_2d.log \
  "\\[hw-cycles\\]|Mismatch|FAIL|SUCCESS"
```

### 3.6 看 `fhe_auto_precomp_gem5_like`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_auto_precomp_gem5_like.log \
  "\\[hw-cycles\\]"
```

### 3.7 看 `fhe_copy_layout`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_copy_layout.log \
  "\\[hw-cycles\\]|SUCCESS|Mismatch|FAIL"
```

### 3.8 看 `fhe_moddown_step`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_moddown_step.log \
  "\\[hw-cycles\\]|SUCCESS|Mismatch|FAIL"
```

### 3.9 看 `fhe_fastks_inner`

```bash
./hardware_baseline/scripts/watch_ara_log.sh \
  hardware_baseline/logs/ara_<时间戳>/run_fhe_fastks_inner.log \
  "\\[hw-cycles\\]|SUCCESS|Mismatch|FAIL"
```

---

## 4. 这套 Ara batch 的意义

这套不是 CKKS 端到端 OpenFHE workload。

它服务的是：

- Ara 上的 FHE-like kernel baseline
- gem5 ↔ Ara 的 kernel 对照
- 确认 benchmark 外壳差异是不是主因

当前最直接的对应关系是：

- `fhe_barrett` ↔ `pmul/bench_barrett.c`
- `fhe_auto_precomp` ↔ `automorph_precomp_rvv`
- `fhe_auto_2d` ↔ standalone 2D HFAuto / indexed permutation route
- `fhe_barrett_gem5_like` ↔ gem5-like Barrett 壳
- `fhe_auto_precomp_gem5_like` ↔ gem5-like precomp 壳
- `fhe_copy_layout` ↔ PrecomputeCore / FastKSCoreExt 中的 limb copy、packing/unpacking
- `fhe_moddown_step` ↔ ApproxModDown final step: `(m - switched) * PInvModq`
- `fhe_fastks_inner` ↔ FastKSCoreExt digit × key accumulation

---

## 5. 当前应如何区分两条线

### 如果目标是软件 workload 主线

看 gem5：

- `MatVec`
- `EvalRotate`
- `EvalMult`
- `EvalAdd`
- `TFHE`

### 如果目标是硬件 baseline 主线

看 Ara：

- `fhe_barrett`
- `fhe_ntt_bfly`
- `fhe_auto_precomp`
- 以及两个 `gem5_like` 壳

不要再把这两条线混起来。
