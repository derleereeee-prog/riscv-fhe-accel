# gem5 最新复跑检查：EvalRotate 拆分与 MatVec 对照

日期：2026-07-09

这份报告只记录两件事：

1. 这次重新跑出来的 `bench_ks_profile` 结果是什么；
2. 它和仓库里已有的 gem5 历史结果是否对得上。

`bench_matvec_load` 也已经重新启动并跑到 measured kernel 前，但在写这份报告时还没有输出最终 cycle，因此先把当前能确认的部分写下来。

---

## 1. 本次实际在跑的对象

这次后台实际运行的是：

1. `benchmark/run_profile`
   - 对应二进制：`benchmark/bin/profile/bench_ks_profile`
   - 作用：把 `EvalRotate` 继续拆成
     - `PrecomputeCore`
     - `FastKSCoreExt`
     - `ApproxModDown`
     - 以及叶子层 `NTT / Barrett / ApproxSwitchCRT / Automorph / ModAdd`

2. `benchmark/run_rvv_matvec_load`
   - 对应二进制：`benchmark/bin/small_rvv/bench_matvec_load`
   - 作用：跑完整的 CKKS `MatVec-64` measured kernel
   - 结构见 `bench_matvec.cpp` / `bench_matvec_load.cpp`

---

## 2. `bench_ks_profile` 最新实测结果

本次 gem5 输出为：

```text
=== EvalRotate breakdown (avg over 5 runs) ===
  Total                      :    7035898 cyc  100.0%

  -- leaf kernels (non-overlapping) --
  NTT (fwd+inv)              :    1264795 cyc   18.0%
  Barrett VV                 :     665870 cyc    9.5%
  Barrett scalar             :          0 cyc    0.0%
  ApproxSwitchCRT            :    1860199 cyc   26.4%
  ModAdd/ModSub              :      21021 cyc    0.3%
  Automorph                  :      35391 cyc    0.5%
  Leaf accounted             :    3847276 cyc   54.7%
  Other (unaccounted)        :    3188622 cyc   45.3%

  -- function-level totals (overlapping, for decomp) --
  PrecomputeCore total       :    2542763 cyc   36.1%
  FastKSCoreExt total        :    2063027 cyc   29.3%
    copy/loop overhead est.  :    1376136 cyc   19.6%
  2x ApproxModDown total     :    1926553 cyc   27.4%
```

---

## 3. 和已有 gem5 历史结果是否一致

结论先说：

> `bench_ks_profile` 这次重新跑出来的结果，和仓库里已有的历史 gem5 结果是对得上的。

最直接的对照对象是：

- [report/legacy_software/REPORT_2026-05-30.md](/home/derleere/NTT-RVV-project/report/legacy_software/REPORT_2026-05-30.md)

该报告中记录的 `EvalRotate` profile 结果就是：

- Total: `7,035,898`
- NTT: `1,264,795`
- Barrett VV: `665,870`
- ApproxSwitchCRT: `1,860,199`
- ModAdd: `21,021`
- Automorph: `35,391`
- Leaf accounted: `3,847,276`
- Other: `3,188,622`
- PrecomputeCore: `2,542,763`
- FastKSCoreExt: `2,063,027`
- ApproxModDown: `1,926,553`

这次现场复跑出来的数字和上面逐项一致。

也就是说：

1. `EvalRotate` 的 gem5 热点拆分链条是可复现的；
2. 之前关于 `keyswitch` 内部瓶颈的分析，不是一次性的偶然日志；
3. 当前 workload 主线里，`automorph` 不是大头，`keyswitch` 内部的数据搬运和 basis switch 才是大头，这个判断是稳定的。

---

## 4. 这对我们当前主线意味着什么

这次结果进一步确认了：

### 4.1 `EvalRotate` 的主要瓶颈不在 automorph

`Automorph` 只占：

- `35,391 cyc`
- `0.5%`

所以如果只围着 permutation / shuffle 打转，解释不了 `EvalRotate` 为什么慢。

### 4.2 真正重的是 keyswitch 内部三段

函数级别上最重的是：

- `PrecomputeCore`: `36.1%`
- `FastKSCoreExt`: `29.3%`
- `2x ApproxModDown`: `27.4%`

这说明：

`EvalRotate` 的关键矛盾是 **keyswitch 数据流**，不是单独某一个 leaf kernel。

### 4.3 叶子层最重的是这三类

叶子层里占比最高的是：

1. `ApproxSwitchCRT`：`26.4%`
2. `NTT`：`18.0%`
3. `Barrett VV`：`9.5%`

这说明如果后面要讲 RVV-based ISA / hardware extension，落点更自然的是：

- vector arithmetic
- CRT / moddown / basis switch dataflow
- keyswitch 内部拷贝与组织方式

而不是只说“FHE 里有很多 shuffle，所以做 permutation unit”。

---

## 5. `bench_matvec_load` 当前状态

这次 `MatVec-64` 不是没跑，而是已经跑到了 measured kernel 前：

已确认输出：

```text
bench_matvec_load: RING_DIM=4096 n=64 baby=8 giant=8 <- matvec_data_rvv
Deserialize done
Plaintext encode done
Warmup done
```

这说明：

1. split MatVec 路径是通的；
2. 反序列化数据没问题；
3. plaintext 重新编码没问题；
4. warmup 已经完成；
5. 现在剩下的是正式 `REPS=3` 的 BSGS MatVec measured kernel。

在这份报告写下时，它还没有输出最终：

- `BENCH MatVec-64 cycles: ...`

所以现在还不能正式说“这次 MatVec 实测数字已经和历史记录对上”。

---

## 6. MatVec 历史 gem5 对照值

仓库里当前应当对照的 MatVec 历史值是：

- [report/legacy_software/REPORT_2026-06-06_BASELINE_FIX.md](/home/derleere/NTT-RVV-project/report/legacy_software/REPORT_2026-06-06_BASELINE_FIX.md)
- [benchmark/MATVEC_SPLIT.md](/home/derleere/NTT-RVV-project/benchmark/MATVEC_SPLIT.md)

其中修正后的干净基线记录为：

- Scalar MatVec-64: `620,043,488`
- RVV MatVec-64: `220,713,354`
- 加速比：`2.81x`

因此等这次 `bench_matvec_load` 跑完后，最直接的检查就是：

1. 这次 RVV MatVec 是否接近 `220,713,354`；
2. 如果接近，则说明 MatVec 这条 gem5 端到端 workload 结果也能和历史主线对上；
3. 如果差得很远，再回头看是不是数据目录、binary、基线库版本、或者当前 gem5 运行壳不同。

---

## 7. 当前可以下的结论

目前已经可以确认：

1. `bench_ks_profile` 的最新 gem5 复跑结果与历史分析完全一致；
2. 因此 `EvalRotate` 的瓶颈判断依然成立：
   - 主瓶颈在 keyswitch 内部；
   - automorph 不是主瓶颈；
   - workload 视角下应该优先盯 `Rotate / MatVec / Keyswitch`，而不是只盯单个 permutation 微核。

当前还不能最终确认：

1. `MatVec-64` 这次现场 gem5 复跑是否已经与 `220,713,354` 对齐；
2. 因为本次后台 run 还没吐最终 cycle。

---

## 8. 下一步

下一步非常直接：

1. 等 `bench_matvec_load` 输出最终 cycle；
2. 立刻把它和 `220,713,354` 做对照；
3. 如果对上，就补一份完整结论：
   - `EvalRotate` 对上；
   - `MatVec` 对上；
   - 说明 gem5 的 CKKS workload 主线结果是可复现的。
