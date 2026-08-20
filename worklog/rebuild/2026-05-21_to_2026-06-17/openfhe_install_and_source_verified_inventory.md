# OpenFHE 安装树与源码树：逐路径证据（截至 `c317bdb`）

## 范围和结论边界

`c317bdb` 中 `openfhe-install-purescalar/` 共 **357** 个 Git 受控路径、3,955,056 B；它是当时编译/链接所用的安装前缀，不是可随意重新生成的缓存。逐路径 blob、mode、大小和当前状态由本目录 `generate_c317bdb_manifest.sh` 输出；该脚本本次已实际运行，统计为 `SAME_CONTENT=470`、`SAME_SYMLINK_TARGET_TEXT=1`、`CHANGED_CONTENT=20`、`MISSING_FROM_CURRENT_TREE=13`（总快照 504 条）。

另有 3 个静态库在当前 prefix 中存在但被 Git ignore（合计 52,095,672 B）：`libOPENFHEcore_static.a`、`libOPENFHEpke_static.a`、`libOPENFHEbinfhe_static.a`。它们属于完整安装 prefix 的一部分，**不**能因不在 357 条 manifest 内被排除、重生或清理；关键注入符号审计的结果和限制见 `injection_and_baseline_evidence.md`。这些全局状态不能把安装树单独解释为“可删除”。

安装树的文件类别是：`core` 113、`pke` 124、`binfhe` 26、`cereal` 89、OpenFHE CMake package 配置 4、另有根级 config；全部 **KEEP_IN_PLACE / UNKNOWN_DO_NOT_DELETE**，直至在隔离工作树以同一源码、工具链和配置重建并逐 blob 或可执行行为复核。

## 已逐项锁定的非上游接口/潜在注入边界

下列 7 条是安装树中与本阶段算子接入直接相关、需要和源码树一同保留的历史接口。存在接口不等于该安装 prefix 的热路径实际调用它；直接 header diff 已证实 `purescalar` 对 automorph/Barrett/NTT 三处调用没有保留污染注入，详见 `injection_and_baseline_evidence.md`。blob 和大小来自 `git ls-tree -r -l c317bdb`：

|历史安装路径|blob / 字节|证据角色|状态|
|---|---|---|---|
|`.../core/ntt/ntt-rvv.h`|`e9bd5702` / 28，mode `120000`|链接到仓库 `ntt/ntt-rvv.h`|`KEEP_IN_PLACE`；仅比较链接文本 `../../../../../ntt/ntt-rvv.h`|
|`.../math/hal/intnat/barrett_rvv.h`|`61645dca` / 791|RVV Barrett 外部函数声明；单独存在不等于已注入调用|`KEEP_IN_PLACE`|
|`.../math/hal/intnat/mubintvecnat.h`|`17302330` / 25,562|NativeVector 的 ModAdd 接口及实现上下文；header diff 显示无 Barrett fast-path 调用|`KEEP_IN_PLACE`|
|`.../math/hal/intnat/transformnat-impl.h`|`f9365e82` / 55,541|CRT/NTT 蝶形实现接入点；header diff 显示 CT/GS 而非 vector NTT 调用|`KEEP_IN_PLACE`|
|`.../math/hal/intnat/transformnat.h`|`4370165d` / 27,831|NTT 声明层|`KEEP_IN_PLACE`|
|`.../lattice/hal/default/poly-impl.h`|`4da9ef54` / 21,803|Poly 与 ModAdd 调用链|`KEEP_IN_PLACE`|
|`.../lattice/hal/default/dcrtpoly-impl.h`|`0fec6625` / 91,239|DCRTPoly 调用链|`KEEP_IN_PLACE`|

`ntt-rvv.h` 是符号链接；任何用会解引用的散列命令得出的“内容变了”结论均无效。本审计只把其链接文本相同标为 `SAME_SYMLINK_TARGET_TEXT`。

## 当前源码树的证据，不等于可重建证据

当前 `openfhe-development/` 的 Git `HEAD` 为 `32362085fcfa8133f86a4e81d4440734c984b16d`，存在 5 个已修改路径：`poly-impl.h`、`poly.h`、`mubintvecnat.h`、`transformnat-impl.h`、`base-leveledshe.cpp`；并有未跟踪的 `barrett_rvv.h`、`ntt/ntt-rvv.h`。这说明它仍是实现证据，且当前工作状态已偏离其自身 HEAD；**不能**以“安装前缀名含 purescalar”推断其源码纯标量，也不能删除、覆盖或移动。

## 编译定位证据

安装的 `OpenFHEConfig.cmake` 记录绝对前缀 `/home/derleere/NTT-RVV-project/openfhe-install-purescalar`，并记录 clang 18.1.3 与 `MATHBACKEND=4`。因此任何目录重组前，必须先在所有 CMakeLists、Makefile、脚本和报告中逐处替换/验证该绝对路径，随后执行重配、重编译和基线检查。此阶段未执行重建或性能复跑。
