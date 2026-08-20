# 独立验证指南：如何检查这些结果是否可信

**目的**：让你不依赖我的说法，自己跑命令核对每一项。每条都给**命令 + 预期结果**，
对得上就可信，对不上就有问题。

约定：
```bash
cd /home/derleere/NTT-RVV-project
LLVMOBJ=/usr/lib/llvm-18/bin/llvm-objdump   # 能正确解码 RVV 指令（GNU objdump 不行）
GEM5="$HOME/gem5.opt $HOME/NTT-RVV-project/gem5-model/main.py"
```

---

## 检查 1：三个库的状态是否如我所说

**为什么**：整套加速比的可信度建立在"纯标量库真没向量、RVV 库真有向量、
clang18 基线没被注入污染"这三件事上。

```bash
# (1) 纯标量库：应为 0（ISA 无 V，物理上不可能有 RVV 指令）
$LLVMOBJ -d openfhe-install-purescalar/lib/libOPENFHEcore_static.a 2>/dev/null \
  | grep -cE "vsetvli|vadd\.vv|vle64\.v|vmulhu"
# 预期：0

# (2) RVV 库：应 >0（有大量向量指令）
$LLVMOBJ -d openfhe-install/lib/libOPENFHEcore_static.a 2>/dev/null \
  | grep -cE "vsetvli|vle64\.v" | head
# 预期：一个较大的数（数千以上）

# (3) clang18 自动向量化基线：不应再有 NTT 注入残留
nm openfhe-install-clang18/lib/libOPENFHEcore_static.a 2>/dev/null \
  | grep -c "ntt_korn_lambiote_vector\|intt_pease_vector"
# 预期：0  （若 >0 说明污染没修干净）
```

---

## 检查 2：二进制是否纯净

**为什么**：库干净不够，实际测的二进制也要对。纯标量二进制必须 0 向量指令，
否则"纯标量口径"就是假的。

```bash
cd benchmark
# 纯标量二进制：应全 0
for b in bench_ntt_native bench_add bench_rotate bench_pmul bench_matvec_load bench_tfhe_core; do
  echo -n "purescalar/$b: "
  $LLVMOBJ -d bin/purescalar/$b 2>/dev/null | grep -cE "vsetvli|vadd\.vv|vle64\.v|vmulhu"
done
# 预期：全部 0
cd ..
```

---

## 检查 3：注入审计——scalar 不调向量、RVV 调向量

**为什么**：这是上次抓出污染的方法。scalar 二进制若调用了我们的向量符号，就是污染。

```bash
cd benchmark
# scalar（自动向量化基线）二进制：不应调用我们的向量 NTT
echo -n "scalar bench_rotate calls vector-NTT: "
$LLVMOBJ -d bin/small/bench_rotate 2>/dev/null | grep -cE "jal.*ntt_korn_lambiote_vector"
# 预期：0

# RVV 二进制：应调用向量 NTT
echo -n "rvv bench_rotate calls vector-NTT: "
$LLVMOBJ -d bin/small_rvv/bench_rotate 2>/dev/null | grep -cE "jal.*ntt_korn_lambiote_vector"
# 预期：>0（通常 1）
cd ..
```

> 关键区别：**污染** = scalar 二进制 `jal 我们的函数` >0；**编译器自动向量化** =
> 二进制有 RVV 指令但 `jal 我们的函数` =0（是 clang 自己生成的，不是我们的代码）。

---

## 检查 4：复现关键 cycle 数（最硬的验证）

**为什么**：表里的加速比都是 cycle 数算出来的。自己重跑 gem5，看 cycle 数对不对得上。
每个约几分钟到几十分钟（纯标量 MatVec 最慢，~半小时）。

```bash
cd benchmark

# NTT(1024) 三口径 —— 应分别约 109,780 / 47,001 / 6,678（per-NTT）
$GEM5 bin/purescalar/bench_ntt_native 1024 2>&1 | grep per-NTT   # 预期 ~109,780
$GEM5 bin/small/bench_ntt_native       1024 2>&1 | grep per-NTT   # 预期 ~47,001
$GEM5 bin/small_rvv/bench_ntt_native   1024 2>&1 | grep per-NTT   # 预期 ~6,678

# EvalAdd 三口径 —— 验证"1× 是自动向量化"这个最有争议的点
$GEM5 bin/purescalar/bench_add 2>&1 | grep "EvalAdd cycles"   # 预期 ~740,685（纯标量，4.65×）
$GEM5 bin/small/bench_add       2>&1 | grep "EvalAdd cycles"   # 预期 ~157,704（自动向量化，~1×）
$GEM5 bin/small_rvv/bench_add   2>&1 | grep "EvalAdd cycles"   # 预期 ~159,301

# MatVec 端到端（最重，~30min/个）—— 纯标量 vs RVV
$GEM5 bin/purescalar/bench_matvec_load matvec_data_scalar 2>&1 | grep "BENCH MatVec"  # ~1,575,693,536
$GEM5 bin/small_rvv/bench_matvec_load  matvec_data_rvv    2>&1 | grep "BENCH MatVec"  # ~220,713,354
cd ..
```

cycle 数对得上（±几百，gem5 确定性仿真应几乎完全一致）→ 表里的加速比成立。

---

## 检查 5：交叉自洽（数字之间应互相印证）

**为什么**：独立测出来的数字若能互相对上，造假的概率极低。

1. **纯标量 NTT ≈ 手写对照组**：
   纯标量 OpenFHE NTT(1024)=109,780，与独立写的手写对照组（`ntt/bench_ntt_ref`）
   的 104,394 应接近（都是真标量 NTT，~5% 内）。两套独立代码对上 = 可信。
   ```bash
   $GEM5 ntt/bin/bench_ntt_ref 2>&1 | grep "p=1024"   # scalar 约 104,394
   ```

2. **TFHE 的 NTT 自洽**：bench_tfhe_core 纯标量 NTT per-pair=219,548，
   应 ≈ 2 × standalone 109,780 = 219,560。对上。

3. **EvalMult 含 4 个 NTT**：纯标量 EvalMult 比自动向量化高的部分，
   应主要来自 NTT 那 4 次的差值（约 4×(109,780-47,001)≈251K×... 量级吻合）。

---

## 检查 6：源码没被我偷偷改坏

**为什么**：确认 OpenFHE 源码恢复到注入态、没有意外残留。

```bash
# openfhe-development 应只有 4 个注入文件被改（RVV 库用的），其余=HEAD
git -C openfhe-development diff --name-only
# 预期正好这 4 个：
#   CMakeLists.txt
#   src/core/include/lattice/hal/default/poly-impl.h
#   src/core/include/math/hal/intnat/mubintvecnat.h
#   src/core/include/math/hal/intnat/transformnat-impl.h

# 被污染前的原始头文件备份还在（可对照）
ls .contam_bak/
ls openfhe-install-clang18/include/openfhe/core/math/hal/intnat/transformnat-impl.h.vecbak_*
```

---

## 一句话总结怎么判断我有没有问题

- **检查 1-3** 几分钟跑完，确认"库和二进制的口径标签是真的"（纯标量真没向量、没污染）。
- **检查 4** 重跑 gem5，确认"cycle 数是真测出来的"（这是最硬的）。
- **检查 5** 确认"数字互相自洽"（手写对照组和纯标量 OpenFHE 独立对上）。

任何一条对不上，就来找我，说明哪里有问题。全对上，表里的加速比就可信。
