# 绑定审计解释

机器生成表：[ara2_0707_0712_binding_audit_2026-08-17.tsv](../../analysis/ara2_0707_0712_binding_audit_2026-08-17.tsv)。它只描述当前文件系统状态，不把当前 ELF 追认成历史运行 ELF。

## 直接发现

- 20 个 app 都能找到至少 2 个阶段日志，说明日志侧覆盖完整；不能据此证明每轮使用了同一个 ELF。
- 当前 `apps/bin` 中有些 ELF 明显来自后续修改：`fhe_barrett` mtime 为 08-10，`fhe_moddown_step`、`fhe_ntt_kl_pease`、`fhe_poly_mac_direct` mtime 为 07-13；这些都晚于对应阶段日志，必须标 UNKNOWN。
- `fhe_auto_2d`、`fhe_evalrotate_like` 等 ELF mtime 接近阶段日志，但仍缺少日志中记录的 ELF SHA-256，因此只能标 UNKNOWN，不能自动升级为 VALID。
- 每个 app 当前只有约 3 个“源文件”与 3 个生成文件（统计排除了 `data.S` 和 `.o`）；源树哈希可用于后续重建前后比对，但不是历史证明。

## 整理决定

1. 阶段日志本身可以作为历史证据归档候选，但必须保留失败、超时和 DPI assertion 文件。
2. 当前 ELF、`data.S`、`.o` 和 app 源目录先不移动；先做不覆盖原件的重建验证，生成新的 ELF 哈希，再与日志补充绑定。
3. 对 mtime 晚于阶段日志的对象，不得用当前文件替代历史文件；若找不到历史 ELF 快照，最终状态保持 `UNKNOWN_DO_NOT_DELETE`。
