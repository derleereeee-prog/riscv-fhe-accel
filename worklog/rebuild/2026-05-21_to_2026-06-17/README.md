# 2026-05-21～06-17：逐文件重审总入口

历史冻结点：`c317bdb`。该 tree 含 **504 个 blob**。以下覆盖矩阵以 `git ls-tree -r -l c317bdb` 为准；它不是“当前目录文件数”。

| 历史对象组 | 数量 | 审计页 | 当前总体状态 |
|---|---:|---|---|
| `automorph/` | 15 | `automorph_verified_inventory.md` | 活跃源码与历史结果混合；部分当前已改 |
| `ntt/` | 7 | `ntt_verified_inventory.md` | 主实现当前已改；j-vector 是保留的失败候选 |
| `pmul/` | 15 | `pmul_verified_inventory.md` | 后续研究继续修改，不能迁移活跃源码 |
| `decomp/` | 12 | `decomp_verified_inventory.md` | override/profile 是复现证据；部分当前已改 |
| `benchmark/` | 38 | `benchmark_verified_inventory.md` | 包含 464 MiB TFHE keys 和两组 MatVec 数据，全部保留 |
| `openfhe-install-purescalar/` | 357 | `environment_results_reports_verified_inventory.md` | 不可重定位安装树，含绝对路径，必须保留 |
| `results/` | 28 | `environment_results_reports_verified_inventory.md` | 配置/统计来源未闭合，`UNKNOWN_DO_NOT_DELETE` |
| `.contam_bak/` | 4 | `environment_results_reports_verified_inventory.md` | 污染修正的一手证据，必须保留 |
| `report/` | 10 | `environment_results_reports_verified_inventory.md` | 全部有当前 rename 路径或后续内容，按报告状态保存 |
| `gem5-model/` | 3 | `environment_results_reports_verified_inventory.md` | 当前 main.py 已改，历史运行需 worktree |
| `example-ofhe-app/` | 3 | `environment_results_reports_verified_inventory.md` | build/m5out 尚未建立对应关系 |
| `reference-paper/` | 3 | `environment_results_reports_verified_inventory.md` | 历史参考，保留 |
| 根目录单文件 | 9 | `environment_results_reports_verified_inventory.md` | 除已确定报告外一律 `UNKNOWN_DO_NOT_DELETE` |

本重审已经完成“历史 Git blob 的全量边界、每一组的当前差异、源/文档/数据角色”的第一层；尚未完成的是逐条**实际复跑**与每个生成二进制、日志、安装树外部依赖的 hash 映射。因而本目录任何文件都不授权移动/删除，只授权继续核验。
# 2026-05-21～2026-06-17 重建审计：入口与完整逐路径证据

本目录是正在进行的第一阶段重审，不是移动清单，也不是删除授权。审计锚点是 Git 快照 `c317bdb`（2026-06-17）。所有仍无足够证据的现存文件均为 `UNKNOWN_DO_NOT_DELETE`。

## 逐路径清单（504 条）的生成与复核

`generate_c317bdb_manifest.sh` 是完整清单的可重复生成器：它逐一列出快照中的每个路径、Git mode、blob ID、字节数、路径和当前状态；不会写入、移动或删除项目文件。它对 mode `120000` 的符号链接比较链接文本，特意避免把 `ntt-rvv.h` 的符号链接误判为内容变更。

本次运行的冻结输出已保存为 `c317bdb_manifest_2026-08-15.tsv`（504 条）；它是这次审计时刻的逐路径证据。以后需要刷新当前状态时，运行脚本并产生一个新的带日期输出，绝不覆写这份证据。

```bash
bash worklog/rebuild/2026-05-21_to_2026-06-17/generate_c317bdb_manifest.sh > /tmp/c317bdb-manifest.tsv
```

输出中的 `SAME_CONTENT` / `SAME_SYMLINK_TARGET_TEXT` 是二进制内容或链接目标与历史快照一致的证据；`CHANGED_CONTENT`、`MISSING_FROM_CURRENT_TREE` 和后续发现但未在快照中的文件都不得据此删除。各模块文档说明其功能、历史位置、结果和拟议状态。

本次已实际运行生成器并得到 504 条：470 条 `SAME_CONTENT`、1 条 `SAME_SYMLINK_TARGET_TEXT`、20 条 `CHANGED_CONTENT`、13 条 `MISSING_FROM_CURRENT_TREE`。这是当前树相对历史快照的比对，不是对未跟踪文件的归类完成声明。

本目录的覆盖页：`automorph_verified_inventory.md`、`ntt_verified_inventory.md`、`pmul_verified_inventory.md`、`decomp_verified_inventory.md`、`benchmark_verified_inventory.md`、`environment_results_reports_verified_inventory.md`、`openfhe_install_and_source_verified_inventory.md`、`references_and_root_assets_verified_inventory.md`。这些文件都只写证据和保留状态；尚无任何“移到哪里”的执行清单。

`results_interpretation_verified.md` 单独固定三种 baseline、端到端/外推的边界，防止整理时把历史 speedup 表误合并。

`relocation_dependency_audit.md` 与 `c317bdb_path_references_2026-08-15.tsv` 冻结了移动前必须同步处理的 142 条历史引用；在该闭环前，第一阶段所有对象的拟议位置都是原位保留。

`openfhe_prefix_filesystem_inventory.md` 补列 Git ignore 的静态库和另外三个 OpenFHE prefix，避免把“504 个受控文件”误说成工作区全部资产。

`chronological_evidence_timeline.md` 以报告日期、原始输出和 commit boundary 重建顺序，明确 Git 的 06-17 聚合快照不能伪装成逐日提交历史。

`phase_related_non_git_filesystem_manifest_2026-08-15.tsv` 冻结了本阶段根目录中 1,310 个未进入根 Git index 的现存对象（633,412,203 B）；它包括 build/m5out、结果、四个 OpenFHE prefix，所有行均为 `UNKNOWN_DO_NOT_DELETE`。`openfhe-development/` 是独立 Git 仓库，另按其 own HEAD/status 审计，不被此根仓库未跟踪清单扁平化。

`openfhe_source_and_build_tree_inventory.md` 记录该独立源码仓库的 dirty 状态，以及 4 个 CMake build tree 到 install prefix 的直接配对证据。

`openfhe_development_manifest_2026-08-15.tsv` 则给出该独立仓库 645 条路径的冻结状态，覆盖其受控源码、gitlink 与未跟踪注入 headers。

`primary_data_and_archive_sha256_2026-08-15.txt` 锁定两份 MatVec 数据集、TFHE key/data 和四组 OpenFHE archives 的字节身份，供任何后续备份、迁移或重建后复核。

`phase_completion_audit.md` 给出本阶段“分析/标记”完成性的逐项证明及明确未做项。它不把分析完成伪装成目录迁移或实验复跑完成。
