# 注入、污染备份与 `purescalar` 安装前缀：直接差分证据

此页补正一个不能凭目录名判断的问题。比较的是 `c317bdb` 中 `.contam_bak/` 的 3 个源码备份和同时期 `openfhe-install-purescalar/include/` 的对应已安装 header；比较结果来自逐文件 unified diff，而非报告自述。

## 直接差分结果

|备份路径 → 同期安装 header|备份中存在、安装 header 中不存在的内容|证据结论|
|---|---|---|
|`poly-impl.h`|`automorph_naive_rvv` 声明和 `AutomorphismTransform` 内调用|安装 header 回到非该 automorph 注入实现|
|`mubintvecnat.h`|`barrett_rvv.h` include、`barrett_mul_rvv_u64m1` fast path|安装 header 不含该 Barrett 调用路径|
|`transformnat-impl.h`|`../../../ntt/ntt-rvv.h` include、`ntt_korn_lambiote_vector`、`intt_pease_vector_mulh` 调用|安装 header 回到 CT forward / GS inverse，不含该 NTT 注入|

因此 `.contam_bak/` 不是普通备份：它保存了**污染/注入版本**的明确源码证据；而名为 `openfhe-install-purescalar` 的历史安装 header 在上述三条调用路径上是干净的。

安装 prefix 还有 3 个被 Git ignore、却真实存在的静态库：`libOPENFHEcore_static.a`（10,909,296 B）、`libOPENFHEpke_static.a`（38,635,346 B）、`libOPENFHEbinfhe_static.a`（2,551,030 B）。本次对这三者执行了 `llvm-nm`，在 `ntt_korn_lambiote_vector`、`intt_pease_vector_mulh`、`automorph_naive_rvv`、`automorph_precomp_rvv`、`barrett_mul_rvv_u64m1` 五个符号上均无匹配。这是当前库的有限符号证据，强于只看 header；但不等同于完整反汇编、编译旗标审计、当前可执行文件审计或历史运行复现。

## 与历史报告的对应关系

`REPORT_2026-06-06_BASELINE_FIX.md` 声称污染来自 vector NTT 被烘焙进旧 scalar 静态库，并提出从干净源码独立重建。上述 header diff 与五个关键符号的 `llvm-nm` 无匹配共同支持“当前 purescalar prefix 未保留这些已知注入符号”；但 gem5 重跑未执行。因此结论状态为 `STATIC_SOURCE_AND_SYMBOL_EVIDENCE_NOT_RUNTIME_RERUN`。

`barrett_rvv.h` 在 purescalar 安装树内存在（并且 `ntt-rvv.h` 是指向仓库 NTT header 的相对符号链接），不能据此反推调用已经注入。**声明/链接存在**与**热路径调用存在**必须分开记录。

## 处置

- `.contam_bak/`：`PRIMARY_CONTAMINATION_EVIDENCE`，原位保留；
- `openfhe-install-purescalar/`：`PRIMARY_BASELINE_BUILD_EVIDENCE`，原位保留，不能改名后假定仍是“纯标量”；
- 两者都不能作为“过程文件”清理，也不能由本页直接导出性能结论。
