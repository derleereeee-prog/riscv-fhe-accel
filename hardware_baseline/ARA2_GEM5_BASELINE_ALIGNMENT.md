# Ara2 与 gem5 基线对齐说明

日期：2026-07-08

这份文档只回答三个问题：

1. 我现在搬到 Ara2 里的 `fhe_*` 到底是什么；
2. 它们和原来 gem5 / OpenFHE / standalone benchmark 的关系是什么；
3. 哪些可以作为“ISA 扩展前 baseline”，哪些暂时不能。

---

## 1. 先把名词说清楚

这里说的“微核”，不是操作系统里的 microkernel。

这里的意思是：

> 从现有 FHE 软件实现里，抽出一个真实热点算子，去掉框架层、上下文生成、序列化、密钥生成等外围逻辑，只保留最核心的一段计算，单独构造成一个可复现、可计时的小程序。

这样做的目的不是替代原来的软件实验，而是为了回答另一类问题：

- 如果只看某个热点 kernel，本身在未扩展 RVV 硬件上跑起来有多贵？
- 这个 kernel 的慢，主要是乘法规约、置换、还是访存？
- 将来如果加一条 ISA / 硬件扩展，应该和哪个 kernel 做 before/after 对比？

---

## 2. 两个平台各自负责什么

### 2.1 gem5 负责什么

gem5 这条线的职责是：

- 证明当前 RVV 软件工作对真实 FHE workload 有价值；
- 给出端到端 workload 的 cycle 数；
- 帮助判断哪个 kernel 值得继续往硬件方向推进。

它回答的是：

- `EvalMult`、`EvalRotate`、`MatVec`、`TFHE bootstrap` 这些真实 workload 里，谁最热；
- 现有手写 RVV 软件之后，还剩下哪些瓶颈。

### 2.2 Ara2 负责什么

Ara2 这条线的职责是：

- 提供“未扩展 RVV RTL baseline”；
- 让我们把某个 kernel 放到真实 RVV RTL datapath 上看；
- 为后续 custom ISA / RTL 修改准备 before 数字。

它回答的是：

- 这个 kernel 在真实 RVV 硬件实现上大概怎么跑；
- `hw-cycles` 有多少；
- 它更像是 lane ALU 问题、permutation 问题，还是 indexed/strided memory 问题。

### 2.3 结论

所以：

- **gem5 旧结果不是白做的**；
- 但 **Ara2 也不是去复刻整套软件工作**；
- 正确关系是：**gem5 选题，Ara2 落硬件 baseline**。

---

## 3. 当前 Ara2 里四个 `fhe_*` 的真实身份

### 3.1 `fhe_barrett`

Ara 路径：

- [external_repos/ara/apps/fhe_barrett/main.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_barrett/main.c)
- [external_repos/ara/apps/fhe_barrett/kernel/barrett.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_barrett/kernel/barrett.c)

原软件来源：

- [pmul/barrett_rvv.c](/home/derleere/NTT-RVV-project/pmul/barrett_rvv.c)
- [pmul/bench_barrett.c](/home/derleere/NTT-RVV-project/pmul/bench_barrett.c)

它代表什么：

- 向量 `Barrett modmul` kernel；
- 对应 FHE 里的 modular multiply / reduction 热点；
- 更靠近 `EvalMult`、NTT twiddle multiply、keyswitch 里的模乘链。

它不代表什么：

- 不代表完整 `EvalMult`；
- 不代表 OpenFHE 框架层；
- 不代表 memory-heavy permutation。

结论：

- **这是标准的 pre-extension baseline kernel。**

---

### 3.2 `fhe_ntt_bfly`

Ara 路径：

- [external_repos/ara/apps/fhe_ntt_bfly/main.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_ntt_bfly/main.c)
- [external_repos/ara/apps/fhe_ntt_bfly/kernel/ntt_bfly.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_ntt_bfly/kernel/ntt_bfly.c)

原软件来源：

- `benchmark/bench_ntt_native.cpp`
- `benchmark/bench_ntt_j_vec.cpp`
- `ntt/` 目录里的 NTT kernel

它代表什么：

- 单层 butterfly + twiddle multiply 的算术核心；
- 用于隔离 NTT 里的乘法规约部分。

它不代表什么：

- 不代表完整 NTT 的阶段组织；
- 不代表 Korn-Lambiotte / Pease 那种 layout 设计；
- 不能直接回答 stride / permutation 造成的完整 NTT 代价。

结论：

- **这是 NTT 算术内核 baseline，不是完整 NTT baseline。**

---

### 3.3 `fhe_auto_precomp`

Ara 路径：

- [external_repos/ara/apps/fhe_auto_precomp/main.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_precomp/main.c)
- [external_repos/ara/apps/fhe_auto_precomp/kernel/auto_precomp.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_precomp/kernel/auto_precomp.c)

原软件来源：

- [automorph/automorph_precomp_rvv.c](/home/derleere/NTT-RVV-project/automorph/automorph_precomp_rvv.c)
- `poly-impl.h` 里实际接入 OpenFHE 的 `automorph_precomp_rvv`

从仓库现状看，它是当前 active 的 OpenFHE 集成版本：

- [automorph/README.md](/home/derleere/NTT-RVV-project/automorph/README.md) 明确写了：
  - `automorph_precomp_rvv.c` 是 **OpenFHE integration**
  - `automorph_rvv.c` 是 **Standalone benchmark**

它代表什么：

- 你当前软件主线真正使用的 automorphism baseline；
- precompute table 驱动的 gather / sequential store 路径；
- 是 `EvalRotate` 当前软件版本里更接近真实的 automorph kernel。

它不代表什么：

- 不代表 2D HFAuto 方案；
- 不代表你希望未来靠 ISA 扩展扶起来的候选新算法。

结论：

- **这是当前最应该作为“软件主线对应的 Ara baseline”的 automorph kernel。**

---

### 3.4 `fhe_auto_2d`

Ara 路径：

- [external_repos/ara/apps/fhe_auto_2d/main.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_2d/main.c)
- [external_repos/ara/apps/fhe_auto_2d/kernel/auto_2d.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_2d/kernel/auto_2d.c)

原软件来源：

- [automorph/automorph_rvv.c](/home/derleere/NTT-RVV-project/automorph/automorph_rvv.c)
- [automorph/bench_automorph.c](/home/derleere/NTT-RVV-project/automorph/bench_automorph.c)

它代表什么：

- 2D HFAuto 风格的 standalone automorphism kernel；
- 重点观察 `vloxei64 + vrgather + vsoxei64` 这条 permutation datapath；
- 更适合当“未来 ISA 扩展候选的受益对象”。

它不代表什么：

- **它不是你当前 OpenFHE 主线正在用的 automorph baseline**；
- 不能直接拿来替代 `fhe_auto_precomp` 做“现有软件基线”；
- 不能直接当成当前 `EvalRotate` 的代表实现。

结论：

- **它现在的角色是 exploratory candidate，不是正式主 baseline。**

---

## 4. 一张表说死当前对齐关系

| Ara kernel | 对应原始软件对象 | 当前是否属于软件主线 | 在硬件 baseline 里的角色 |
|---|---|---:|---|
| `fhe_barrett` | `pmul/barrett_rvv.c` / `pmul/bench_barrett.c` | 是 | 正式 baseline |
| `fhe_ntt_bfly` | `ntt/` + `benchmark/bench_ntt_*` 的算术子核 | 部分对应 | 正式 baseline，但只代表算术子核 |
| `fhe_auto_precomp` | `automorph_precomp_rvv.c` / OpenFHE `AutomorphismTransform` | 是 | 正式 baseline |
| `fhe_auto_2d` | `automorph_rvv.c` / `bench_automorph.c` | 否 | 候选方案 / 探索项 |

---

## 5. 那么“现在该和 gem5 对齐什么”

这里必须分成两类。

### 5.1 不需要重跑的

这些是已有软件主结论，应该直接继承：

- `EvalMult(ct, pt)`
- `EvalRotate`
- `MatVec`
- `TFHE gate bootstrap`

这些数字已经在原报告里存在，它们的任务是：

- 证明热点存在；
- 证明软件 RVV 有价值；
- 决定后续硬件该打哪几个 kernel。

这些不是现在 Ara microkernel 要重新替代的对象。

### 5.2 需要对齐口径的

这些是为了把 Ara kernel 和 gem5 microbenchmark 放到同一语义层面：

1. `fhe_barrett` 对 `pmul/bench_barrett.c`
2. `fhe_auto_precomp` 对当前 active automorphism 路径
3. `fhe_auto_2d` 对 `automorph/bench_automorph.c`
4. `fhe_ntt_bfly` 对 gem5 侧 NTT microbenchmark，但要明确它只是 butterfly 子核

这里的对齐目标不是“数字必须接近”，而是：

- 算法对象一致；
- 输入规模一致；
- scalar / RVV 的口径一致；
- 明确知道各自测的是 kernel 还是 end-to-end。

---

## 6. gem5 这边下一步该怎么复核

原则只有一个：

> 如果要补跑 gem5，只能跑现有 benchmark，不能改程序，不能重新发明口径。

当前仓库里现成入口已经有：

### 6.1 Barrett

- [pmul/Makefile](/home/derleere/NTT-RVV-project/pmul/Makefile)
- target: `run_bench`

作用：

- 这是和 `fhe_barrett` 最直接的一组对照。

### 6.2 2D automorph

- [automorph/Makefile](/home/derleere/NTT-RVV-project/automorph/Makefile)
- target: `run`

作用：

- 这是和 `fhe_auto_2d` 最直接的一组对照；
- 但它对应的是 standalone 2D HFAuto 路线，不是当前 OpenFHE 主线。

### 6.3 end-to-end OpenFHE / TFHE

- [benchmark/Makefile](/home/derleere/NTT-RVV-project/benchmark/Makefile)
- target:
  - `run_rvv_pmul`
  - `run_rvv_rotate`
  - `run_rvv_matvec`
  - `run_rvv_tfhe_core`
  - `run_rvv_blindrotate`
  - 以及对应 scalar 版本

作用：

- 这些用于保住原来的 workload 级结论；
- 不是拿来直接和 Ara microkernel 一一对应的。

---

## 7. 当前建议的正式 baseline 结构

如果现在就开始“ISA 扩展前 baseline”整理，我建议结构固定成两层：

### 第一层：软件工作主结论

来源：现有 gem5 端到端报告。

保留对象：

- `EvalMult`
- `EvalRotate`
- `MatVec`
- `TFHE bootstrap`

用途：

- 说明真实 workload 价值；
- 说明哪个 kernel 值得打。

### 第二层：硬件前微核 baseline

来源：Ara2 RTL + 对应 gem5 standalone microbenchmark。

正式项：

- `Barrett`
- `automorph_precomp`
- `NTT butterfly`

探索项：

- `automorph_2d`

这样分之后，叙事才不会乱：

- 现在真实软件最好版本是什么：看 gem5 workload；
- 现在未扩展 RVV 硬件上热点 kernel 多贵：看 Ara baseline；
- 将来 ISA 扩展主要想扶哪条算法：看 exploratory candidate。

---

## 8. 现在不应该做的事

1. 不要把 `fhe_auto_2d` 当成当前软件主 baseline。
2. 不要拿 Ara `sw-cycles` 直接替代 gem5 原有 workload 结论。
3. 不要为了“统一口径”去重写旧 benchmark。
4. 不要一上来就跑完整 OpenFHE 到 Ara。

---

## 9. 下一步执行顺序

建议顺序：

1. 先复核 `pmul/bench_barrett.c`，因为它和 `fhe_barrett` 对应最直接；
2. 再复核 `automorph/bench_automorph.c`，明确它只对应 2D 路线；
3. 然后把 `fhe_auto_precomp` 和现有 `EvalRotate` / profile 关系串起来；
4. 最后再决定要不要补一个 gem5 侧更贴近 `precomp` 的 standalone automorph benchmark。

这条线走完之后，Ara 和 gem5 的角色边界就清楚了，后面再讨论 ISA 扩展才不会继续混口径。

---

## 10. 当前复核状态

### 10.1 已找到的历史 gem5 日志

仓库里已经存在这批结果：

- [results/pre_extension_baseline_2026_07/logs/barrett.log](/home/derleere/NTT-RVV-project/results/pre_extension_baseline_2026_07/logs/barrett.log)
- [results/pre_extension_baseline_2026_07/logs/automorph_run.log](/home/derleere/NTT-RVV-project/results/pre_extension_baseline_2026_07/logs/automorph_run.log)
- [results/pre_extension_baseline_2026_07/logs/ntt_j_vec.log](/home/derleere/NTT-RVV-project/results/pre_extension_baseline_2026_07/logs/ntt_j_vec.log)

其中已经包含我们现在最需要的两类对照：

1. `bench_barrett`
2. `bench_automorph`

### 10.2 `bench_barrett` 历史结果

`barrett.log` 中可直接看到：

- `N=4096, q~50bit`: scalar `121447`, rvv `18482`, `6.5x`
- `N=4096, q~55bit`: scalar `162652`, rvv `18482`, `8.8x`

这和 Ara `fhe_barrett` 的对象是一致的：都是 standalone Barrett kernel。

### 10.3 `bench_automorph` 历史结果

`automorph_run.log` 中可直接看到：

- `N=4096, k=257`: scalar `86031`, `automorph_rvv=2522`, `34.1x`

这和 Ara `fhe_auto_2d` 的对象是一致的：都是 standalone 2D HFAuto / indexed permutation 路线。

### 10.4 当前“现场重跑”为什么没成功

今天直接执行：

- `make run_bench`（在 `pmul/` 下）

会失败在：

- `gem5-model/main.py` 当前默认申请 `8GiB`
- 当前环境里 `mmap 8GiB` 失败

具体位置：

- [gem5-model/main.py](/home/derleere/NTT-RVV-project/gem5-model/main.py) 第 73 行：
  - `system.mem_ranges = [AddrRange("8GiB")]`

另外，历史日志里出现过：

- `gem5-model/main.py --mem-size 2GiB ...`

但**当前版本**的 `main.py` 并不接受 `--mem-size`，今天现场验证会直接报：

- `unrecognized arguments: --mem-size`

这说明一件事：

> 当前仓库里的“默认 make target -> 现场重跑”链路，和生成历史日志时所用的链路，已经不完全一致了。

### 10.5 当前可接受的结论

在不改 benchmark 程序的前提下，当前可以先接受：

1. 历史 gem5 日志可以作为对齐证据使用；
2. 它们足够支持当前的 Ara <-> gem5 语义映射；
3. 如果后面一定要做“今天重新原样跑出一遍”，需要单独修一次 gem5 启动配置链，而不是去改 benchmark 算法本身。
