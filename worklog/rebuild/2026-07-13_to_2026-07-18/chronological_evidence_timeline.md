# 时间线与证据状态

## 07-13：实验设计与 synthetic held-acc

`CONTROLLED_EXPERIMENT_DESIGN.md` 定义 raw MAC、modular product、modular MAC、add-only 及 writeback-per-diagonal/software-held-acc 对照；`held_acc_20260713_214004` 日志完成 `diags=1/4/16` 矩阵。该阶段证明 loop interchange 有收益，但不是真实 FastKS 参数。

同日 `REAL_MODULUS_VALIDATION.md`/`real_moduli_*` 验证 50/51/60-bit generalized Barrett 路径；`FASTKS_PARAMETER_PROBE.md` 确认真实配置约为 `N=4096,sizeQ=7,sizeP=3,digits=3,outTowers=10`，并暴露原 `<=58 bit` kernel 边界。

## 07-14：真实形态 direct kernel

`FASTKS_DIRECT_RESULTS_20260714.md` 和 `fastks_direct_20260714/*retry.log` 记录 `N=4096,digits=3,sizeQ=7,sizeQl=7,sizeP=3,outTowers=10`，两路 accumulator、20/50/51/60-bit modulus。per-digit `5,740,111` HW，held `5,014,890` HW，均 SUCCESS；收益为 12.6343%。同文档明确指出 metadata hoist、loop order、`cj` 复用等混杂因素。

## 07-16～17：公平 metadata 与 mapping

早期 07-16 fair retry/`mapping_sizeql3_n256_correct` 有 `tohost=9223372036854775807`，不能作为成功结果。最终 07-17 `fastks_direct_fair_metadata_*_n256_seq.log` 在计时区外统一预计算 q/mu/shift：baseline 362,321 HW、held 314,627 HW，均 SUCCESS；另有 `sizeQl=3,sizeP=2` mapping 日志失败，不得把它误写成 mapping 成功。成功的非平凡 mapping 证据来自后续 scalar OpenFHE probe，而不是该失败 Ara log。

## 07-17：OpenFHE layout/raw-pointer

`OPENFHE_FASTKS_INTEGRATION_AUDIT.md` 及 `openfhe_fastks_layout_probe_scalar*` 证明真实 `sizeQ=7,sizeQl=6,sizeQlP=9` 的 scalar mapping 与 raw pointer 一致。RVV OpenFHE probe 在 60-bit modulus 下 arithmetic mismatch；该失败归入 modulus-width incompatibility，不归因于 pointer mapping。

## 07-18：gem5、静态核对、受控算术矩阵与收束

gem5 `N=4096,K=64,q≈50bit` held 对照为 `1,507,466 → 394,461` cycles，correctness OK；这是 gem5 kernel-level 证据，不能与 Ara 绝对周期直接比较。Ara 静态反汇编确认 held 的 accumulator/cj/q/mu 驻留、无 vector spill，Barrett 主链完整保留。受控真实 FastKS N=256 矩阵：held full 314,627、product-only 318,538、add-only 81,305，均 SUCCESS；说明剩余成本主要跟随 product/reduction，但 1.24% 差值不是严格 stage 占比。

## 阶段决策

新软件 baseline 是 generalized Barrett + held-acc。后续硬件候选必须在此 baseline 之上减少软件无法继续消除的 product/reduction dependency；不再以 hidden accumulator 或 per-digit writeback 作为主创新依据。
