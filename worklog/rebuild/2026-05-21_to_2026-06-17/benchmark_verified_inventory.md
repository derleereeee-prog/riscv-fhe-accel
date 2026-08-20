# 逐文件重审：Benchmark、MatVec/TFHE 数据（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。历史快照 `c317bdb`，树 `benchmark=ab7c4825ee1bcd06dfb1a49392df1119e5856d1d`，共 **38** 文件、**524,785,765 B**。

## 1. 逐文件分组清单

| 历史文件集合（集合内路径逐项列出） | 已核对用途 | 当前状态 | 处置 |
|---|---|---|---|
| 文档：`BENCH_TASK.md`、`MATVEC_SPLIT.md`、`PROFILE_TASK.md` | 操作 benchmark、KeyGen/计时分离、keyswitch profile 的当期方法/结果 | HEAD 未变 | 保留；其中旧性能表须遵守 06-06 修正 |
| 构建/通用：`Makefile`、`common.h`、`analyze.py` | pure scalar / auto-vector / hand-RVV targets、OpenFHE 连接、BSGS 汇总 | Makefile HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE`；历史命令必须取 blob `189f9331` |
| CKKS operation：`bench_add.cpp`、`bench_pmul.cpp`、`bench_rotate.cpp` | EvalAdd/EvalMult/EvalRotate | `bench_pmul.cpp` HEAD/工作树已改；其余未变 | 保留；变更文件 `UNKNOWN_DO_NOT_DELETE` |
| NTT：`bench_ntt_native.cpp`、`bench_ntt_j_vec.cpp` | OpenFHE native NTT 三口径、j-vector 对照与 correctness | HEAD 未变 | 保留；j-vector 主结论已否决但失败证据有效 |
| MatVec：`bench_matvec.cpp`、`gen_matvec_data.cpp`、`bench_matvec_load.cpp` | 原进程内基准、host/qemu 序列化、gem5 load-only 计时 | HEAD 未变 | 保留，历史端到端工作负载证据 |
| key-switch/profile：`bench_ks_profile.cpp` | leaf 与 function-level breakdown | HEAD 已改 | `UNKNOWN_DO_NOT_DELETE`；历史 profile 需 blob `e64f40fa` |
| TFHE：`bench_tfhe_core.cpp`、`bench_tfhe_batch_ntt.cpp`、`bench_signed_decomp.cpp`、`bench_blindrotate.cpp`、`bench_blindrotate_load.cpp`、`gen_tfhe_data.cpp` | TFHE leaf、batch/j-vector、SignedDecomp、BlindRotate、预生成输入 | HEAD 未变 | 保留；端到端结论需经 06-06 修正 |
| MatVec scalar 数据：`matvec_data_scalar/{cc.bin,ct.bin,mult.bin,rot.bin}` | scalar install 的序列化 context/ciphertext/matrix/rotation 数据 | HEAD 未变 | `PRIMARY_REPRODUCTION_DATA`，必须保留 |
| MatVec RVV 数据：`matvec_data_rvv/{cc.bin,ct.bin,mult.bin,rot.bin}` | RVV install 对应的独立数据集 | HEAD 未变 | `PRIMARY_REPRODUCTION_DATA`，必须保留 |
| TFHE 数据：`tfhe_data/{bskey.bin,cc.bin,ct1.bin,ct2.bin,kskey.bin}` | bootstrapping key、context、两 ciphertext、keyswitch key | HEAD 未变；`bskey.bin`=66,243,197 B，`kskey.bin`=398,475,301 B | `PRIMARY_REPRODUCTION_DATA`，不得删/重生覆盖 |
| 小输出：`tfhe_autovec.txt`、`tfhe_autovec_result.txt`、`tfhe_ksrvv.txt`、`tfhe_purescalar.txt` | 当期 TFHE 结果/空结果记录 | HEAD 未变；其中 `tfhe_autovec_result.txt` 为 0 B | 保留；空文件不等于可删，先核对生成关系 |

以上行覆盖历史 tree 的全部 38 个路径；blob/path/size 的权威清单由 `git ls-tree -r -l c317bdb -- benchmark` 提供。

## 2. 已验证运行关系

- `MATVEC_SPLIT.md` 明确：`gen_*` 在主机/qemu 做 KeyGen 与序列化，`bench_matvec_load` 在 gem5 只计 BSGS MatVec；scalar/RVV 使用各自独立数据目录，不可交叉替换。
- `Makefile` 历史 target 将 pure scalar、自动向量化、手写 RVV 分开；`VERIFICATION_GUIDE` 要求分别检查库中的向量指令、注入调用和 NTT/MatVec cycle。当前 Makefile 已变，因此这些命令均为 `COMMAND_REQUIRES_C317BDB_WORKTREE`。
- `bench_ntt_j_vec.cpp` 自身包含 forward 与 roundtrip 检查；历史报告记录其失败，保留文件和输出比保留“性能优化”标签更重要。
- `bench_ks_profile.cpp` 的 profile 依赖 `profile_counters.h` 与 decomp override；因此它的任何数字必须同时引用这三份历史 blob，不能独立搬运。

## 3. 当前新增生成物/风险

当前 `benchmark/bin/`、`benchmark/m5out/`、`benchmark/logs/` 均不在 c317bdb tree，且有未跟踪 `bench_matvec_profile.cpp`、`bench_pmul_fused_smoke.cpp`、`profile_runtime.cpp`。它们均为 `UNKNOWN_DO_NOT_DELETE`。尤其不可将当前 `bin/small*` 误作 06-17 编译结果，因为 Makefile、PMUL、NTT、decomp、gem5 model 均发生过后续变化。

## 4. 迁移决定

不移动 `benchmark/` 活跃代码或二进制数据。时间目录只建立指向历史 tree/blob、数据 hash 与报告表格的索引。所有 `.bin` 先保留原路径并纳入未来 checksum manifest；在输入版本、生成命令、随机性和运行结果未闭合前，不压缩、不重生、不删除。
