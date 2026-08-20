# `openfhe-development` 源与四个 build 目录：独立仓库审计

`openfhe-development/` 是独立 Git 仓库，而非根仓库受控内容。当前为 detached `HEAD` `32362085fcfa8133f86a4e81d4440734c984b16d`（upstream 提交时间 2025-07-11），有 643 个受控路径、5 个已修改路径、2 个未跟踪路径；占 513,663,898 B。它的当前状态不能被根仓库的 `c317bdb` 完整复原。

已冻结 `openfhe_development_manifest_2026-08-15.tsv`：645 条（634 `SAME_CONTENT`、5 `CHANGED_CONTENT`、4 `SAME_GITLINK`、2 `UNKNOWN_DO_NOT_DELETE`）。4 个 third-party Gitlink 与 snapshot commit 相同；manifest 明确处理 gitlink，避免把子模块目录误报为“文件 hash 变化”。

## 当前修改/未跟踪实现证据

已修改：`poly-impl.h`、`poly.h`、`mubintvecnat.h`、`transformnat-impl.h`、`base-leveledshe.cpp`；未跟踪：`barrett_rvv.h`、`ntt/ntt-rvv.h`。相对自身 HEAD 的文本 diff 为 117 insertions / 175 deletions。它们是本阶段注入源码及随后变动的证据，`UNKNOWN_DO_NOT_DELETE`；严禁清理、checkout 或覆盖。

## build-prefix 配对（由各 `CMakeCache.txt` 直接读取）

|源 build 目录|大小|C/CXX ISA flags|install prefix|CMake 记录|
|---|---:|---|---|---|
|`build/`|110M|`-march=rv64gcv -mabi=lp64d -I/usr/riscv64-linux-gnu/include`|`openfhe-install`|`BUILD_STATIC=ON`, `WITH_BE4=OFF`|
|`build-baseline/`|110M|CXX: `rv64gcv ... -DOPENFHE_DISABLE_EVALMULT_FUSED`; C: `rv64gcv`|`openfhe-install-baseline`|`BUILD_STATIC=ON`, `WITH_BE4=ON`|
|`build-clang18-clean/`|110M|`-march=rv64gcv -mabi=lp64d -I...`|`openfhe-install-clang18`|`BUILD_STATIC=ON`, `WITH_BE4=OFF`|
|`build-purescalar/`|109M|`-march=rv64gc`|`openfhe-install-purescalar`|`BUILD_STATIC=ON`, `WITH_BE4=OFF`|

这些 cache 为“build 目录曾配置为安装到对应 prefix”的直接证据，补上了历史 Makefile 中的绝对 prefix 关系；但 CMake cache 不是编译完成、安装成功、库仍与源码相同或命令可再次执行的证明。尤其当前源码已经被修改，不能从当前源码直接重建并覆盖任一 prefix。

## 处置

源仓库、4 个 build 目录、4 个 install prefix 均应原位 `UNKNOWN_DO_NOT_DELETE`，直到：冻结各 build cache/compile database/archives、通过独立 worktree 从对应源码重建、并以符号/反汇编/工作负载验证与历史实验建立闭环。根仓库未跟踪 manifest 故意不扁平化此独立 Git 仓库。
