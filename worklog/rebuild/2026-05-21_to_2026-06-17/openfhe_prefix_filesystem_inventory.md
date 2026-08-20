# OpenFHE prefix 的文件系统审计（不以 Git 跟踪状态代替资产状态）

历史报告和 Makefile 共同引用四个 prefix；其中仅 `openfhe-install-purescalar/` 的 357 个 include/config 文件进入 `c317bdb`。静态库及其余三个 prefix 是 Git ignore 的真实资产，因而必须单列而不是遗漏。

|当前 prefix|文件/链接数|当前磁盘字节|Config 的 CXX ISA flags|历史关系与处置|
|---|---:|---:|---|---|
|`openfhe-install-purescalar`|360|56,050,728|`-march=rv64gc`|357 条 include/config 由 `c317bdb` 受控；3 个 `.a` 未受控。`PRIMARY_BASELINE_BUILD_EVIDENCE`，原位保留|
|`openfhe-install`|360|56,398,196|`-march=rv64gcv -mabi=lp64d`|历史 Makefile 的 RVV prefix 名称，但当前产生时间/内容与 `c317bdb` 未闭合；`UNKNOWN_DO_NOT_DELETE`|
|`openfhe-install-clang18`|363|56,605,472|`-march=rv64gcv -mabi=lp64d`|历史 Makefile 的自动向量化 scalar-comparator 名称，但当前树未纳入 `c317bdb`；`UNKNOWN_DO_NOT_DELETE`|
|`openfhe-install-baseline`|360|56,392,077|`-march=rv64gcv -DOPENFHE_DISABLE_EVALMULT_FUSED`|未被第一阶段历史 Makefile 引用；不能倒推日期或用途；`UNKNOWN_DO_NOT_DELETE`|

四个 prefix 的 Config 都记录 Clang 18.1.3、OpenFHE 1.3.1、MATHBACKEND=4、静态库目标和绝对项目路径。每个 prefix 当前均有 core/pke/binfhe 三个 `.a`。对四个 core archive 仅检查了五个**已知**注入符号（vector NTT、两类 automorph、Barrett），均无 symbol line；这不是“没有 RVV 指令”或“库完全相同”的证明。

四个 prefix、生成物和相关 outputs 的逐路径冻结表为 `phase_related_non_git_filesystem_manifest_2026-08-15.tsv`：1,310 条、633,412,203 B。`openfhe-development/` 是独立 Git 工作树，不能因根仓库将其忽略就把其约 500 MB 内容塞进同一未跟踪清单；它需要 own HEAD、status 和 upstream diff 作为单独证据。

同样，header 中命中相关文本的数目为 install=8、clang18=5、baseline=8、purescalar=1；其中会包含声明或链接文件，不能直接作为热路径调用计数。完整可信度更高的 purescalar header 差分与 library symbol 限定见 `injection_and_baseline_evidence.md`。

## 不可移动规则

1. 四个 prefix 都含绝对 CMake import prefix，移动即会破坏 package config。
2. 任何清理/重建前必须先分别 checksum 三个 archive、记录 build source/commit/CMake cache、并在隔离目录重配。
3. 不得用其中一个 prefix 覆盖另一个，也不得按名称把 `rv64gcv` 自动称为“污染”或把 `purescalar` 自动称为“所有层面已验证纯标量”。
