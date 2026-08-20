# gem5 微核基线复跑记录

日期：2026-07-08

这份记录只做两件事：

1. 修复当前仓库里 gem5 微核 baseline 的复跑链；
2. 现场重跑关键微核，确认历史结果不是“死日志”。

---

## 1. 本次实际改动

修改文件：

- [gem5-model/main.py](/home/derleere/NTT-RVV-project/gem5-model/main.py)

改动内容：

- 新增 `--mem-size` 参数；
- 默认值保持 `8GiB`；
- `system.mem_ranges` 改为读取 `args.mem_size`。

原因：

- 当前 `make run_bench` 默认会走 `8GiB`，在本机环境下 `mmap 8GiB` 失败；
- 仓库里的历史日志实际是按 `--mem-size 2GiB` 跑出来的；
- 但当前 `main.py` 之前不接受这个参数，导致历史命令不可复现。

这个改动之后，历史命令重新可用。

---

## 2. Barrett 微核：现场复跑成功

命令：

```bash
/home/derleere/gem5.opt \
  -d results/pre_extension_baseline_2026_07/m5out/barrett_rerun \
  gem5-model/main.py --mem-size 2GiB \
  pmul/bin/bench_barrett
```

结果：

### `q~50bit`

| N | scalar | rvv | speedup |
|---|---:|---:|---:|
| 4096 | 121,447 | 18,482 | 6.5x |
| 8192 | 355,119 | 36,914 | 9.6x |
| 16384 | 615,991 | 73,796 | 8.3x |

### `q~55bit`

| N | scalar | rvv | speedup |
|---|---:|---:|---:|
| 4096 | 162,652 | 18,482 | 8.8x |
| 8192 | 241,042 | 36,914 | 6.5x |
| 16384 | 552,113 | 73,778 | 7.4x |

结论：

- 与旧日志 [barrett.log](/home/derleere/NTT-RVV-project/results/pre_extension_baseline_2026_07/logs/barrett.log) 一致；
- `bench_barrett` 现在已经可以在当前仓库里重新跑出来；
- `fhe_barrett` 的 gem5 对照项现在是活的，不是历史残留。

---

## 3. 当前确认下来的基线关系

### 已现场复跑确认

1. `pmul/bin/bench_barrett`
   - 对应 Ara: `fhe_barrett`

1. `automorph/bin/bench_automorph`
   - 对应 Ara: `fhe_auto_2d`

关键结果如下：

#### `N=4096`

| k | scalar | automorph_rvv | speedup |
|---|---:|---:|---:|
| 1 | 86,032 | 2,447 | 35.1x |
| 3 | 86,031 | 2,356 | 36.5x |
| 7 | 86,031 | 2,406 | 35.7x |
| 31 | 86,031 | 2,434 | 35.3x |
| 257 | 86,031 | 2,522 | 34.1x |
| 4095 | 86,031 | 2,323 | 37.0x |

#### `N=8192`

| k | scalar | automorph_rvv | speedup |
|---|---:|---:|---:|
| 1 | 172,047 | 8,834 | 19.4x |
| 3 | 172,047 | 7,947 | 21.6x |
| 7 | 172,047 | 8,718 | 19.7x |
| 31 | 172,060 | 8,135 | 21.1x |
| 257 | 172,047 | 12,401 | 13.8x |
| 8191 | 172,047 | 6,854 | 25.1x |

#### `N=16384`

| k | scalar | automorph_rvv | speedup |
|---|---:|---:|---:|
| 1 | 344,079 | 19,110 | 18.0x |
| 3 | 344,079 | 23,709 | 14.5x |
| 7 | 344,079 | 38,807 | 8.8x |
| 31 | 344,079 | 66,332 | 5.1x |
| 257 | 344,079 | 64,249 | 5.3x |
| 16383 | 344,079 | 20,477 | 16.8x |

结论：

- 与旧日志 [automorph_run.log](/home/derleere/NTT-RVV-project/results/pre_extension_baseline_2026_07/logs/automorph_run.log) 一致；
- `bench_automorph` 现在已经可以在当前仓库里重新跑出来；
- `fhe_auto_2d` 的 gem5 对照项现在也是活的。

### 已有 Ara 结果，尚未在本次 turn 里重新完整仿真确认

1. `fhe_auto_precomp`
   - 已知旧结果：
     - scalar-sw-cycles: `100455`
     - sw-cycles: `26694`
     - hw-cycles: `26635`
   - 对应软件主线：`automorph_precomp_rvv`

---

## 4. 现在能明确说的话

到这一步，至少有一件事已经从“概念对齐”变成“现场可跑”：

> gem5 的微核 baseline 并不是不能复现，问题只是当前仓库丢了 `--mem-size` 入口。

这个入口已经补回来了，`bench_barrett` 和 `bench_automorph` 都已经现场跑通。

下一步继续做的，应该是：

1. 把 `fhe_auto_precomp` 的 Ara baseline 和 gem5 profile 里的 automorph gather 位置对上；
2. 再决定是否继续重跑 Ara `fhe_auto_precomp` / `fhe_auto_2d`；
3. 最后形成一张真正能拿来做硬件前 baseline 的对照表。
