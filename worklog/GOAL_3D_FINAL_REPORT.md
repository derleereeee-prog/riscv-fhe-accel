# Goal 3D — OpenFHE Prefix Identity and Rebuildability

## Executive result

`OPENFHE_PREFIX_CONSOLIDATION_PARTIAL`

四个 install prefix 均完成身份、构建缓存、消费者和只读 CMake package 验证；没有任何 prefix 满足“可证明冗余且无当前读者/独特 provenance”的删除条件，因此本 Goal 未做物理删除。这是有证据约束的 partial，不是失败。

## Identity and source binding

| Prefix | Build cache | Role | Decision |
|---|---|---|---|
| `openfhe-install` | `openfhe-development/build` | 当前 RVV canonical (`rv64gcv`) | 保留 |
| `openfhe-install-baseline` | `openfhe-development/build-baseline` | RVV + `OPENFHE_DISABLE_EVALMULT_FUSED` baseline | 保留历史 distinct |
| `openfhe-install-clang18` | `openfhe-development/build-clang18-clean` | 当前 benchmark scalar-labelled target；实际配置仍为 `rv64gcv` | 保留历史/current reader |
| `openfhe-install-purescalar` | `openfhe-development/build-purescalar` | `rv64gc` pure-scalar reference | 保留历史 distinct |

四个 CMake cache 都绑定到当前 `openfhe-development` checkout，HEAD 为 `32362085fcfa8133f86a4e81d4440734c984b16d`；checkout 当前 dirty，因此历史安装时的精确 source state 只能标记 `SOURCE_BOUND_PARTIAL`。该 checkout 未被修改、清理或重置。

## Consumer and rebuild results

`benchmark/Makefile` 是当前消费者，明确读取 default、baseline 和 clang18 三个 prefix；纯标量 prefix 在审计中被标记为 reproduction-critical historical evidence。每个 prefix 的 `OpenFHEConfig.cmake`、三项静态库和 imported CMake targets 均通过临时外部项目的 `find_package(OpenFHE CONFIG REQUIRED)` 验证；没有在仓库内 configure/build，也没有 benchmark replay。

已建立当前入口：`tools/openfhe/env.sh`（默认 `OPENFHE_VARIANT=current`，指向 `openfhe-install`，支持 baseline/scalar/purescalar）以及只读检查器 `tools/openfhe/check_prefix.sh`。`PROJECT_INDEX.md`、`worklog/ACTIVE_CAPABILITY_MAP.tsv`、`worklog/SCRIPT_CAPABILITY_MAP.tsv` 已记录该约定；历史报告和 provenance literal 未重写。

## Deletion and integrity

删除授权：0；删除文件/字节：0。未触碰 `openfhe-development/`、gem5/Ara outputs、runs/data/logs、observer RTL 或任何 OpenFHE source。未发现可安全归并的 prefix。旧路径 stale live references：0；新增 machine-absolute live references：0；历史 literal 保留。

详细证据见：

- `GOAL_3D_OPENFHE_PREFIX_IDENTITY.tsv`
- `GOAL_3D_OPENFHE_CONSUMER_MAP.tsv`
- `GOAL_3D_OPENFHE_PREFIX_DIFF.tsv`
- `GOAL_3D_OPENFHE_REBUILD_MAP.tsv`
- `GOAL_3D_OPENFHE_DELETION_MANIFEST.tsv`
- `GOAL_3D_EXECUTION_LOG.tsv`

## Final decision

```text
GOAL 3D RESULT = OPENFHE_PREFIX_CONSOLIDATION_PARTIAL
CURRENT OPENFHE CONSUMPTION PATH = tools/openfhe/env.sh -> openfhe-install
PREFIXES DELETED = 0
ACTIVE SOURCE MODIFICATIONS = 0
HISTORICAL PROVENANCE REWRITES = 0
CMAKE PACKAGE CHECKS = 4/4 PASS
NEW BROKEN REFERENCES = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
