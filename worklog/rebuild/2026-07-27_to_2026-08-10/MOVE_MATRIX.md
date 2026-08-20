# 去向矩阵（本阶段）

本阶段不执行物理移动；备份已由用户完成，原始路径是后续命令和报告的引用基础。

|原位置|对象|建议长期位置|当前动作|状态|
|---|---|---|---|---|
|`report/roofline_ara_fhe/`|报告、脚本、logs、data、graphs|保持原目录；由 worklog 索引引用|不移动|已盘点|
|`research/ara_barrett_vminu_correction/`|Candidate S 报告、脚本、runs|保持研究目录；结果列入阶段索引|不移动|已盘点|
|`report/group_meeting/`|阶段汇总|保持会议报告目录|不移动|已交叉核对|
|`data/ara_barrett_v6a5*.csv`|身份/scoreboard/VLSU 派生表|保持根 data；在索引标注生成来源|不移动|已盘点|
|`external_repos/ara/apps/...`|源码、data.S、Makefile 依赖|保持 external repo；禁止复制成第二份“归档源码”|不移动|源位置已核对|
|所有 ELF/dump/pyc/失败或 assertion 日志|生成物/诊断证据|保持原目录|不删除|`UNKNOWN_DO_NOT_DELETE`（除日志明确 PASS/FAIL 字段外）|
|mtime > 2026-08-10 的相关对象|后续 V13～V17/其它阶段资产|保持原目录，交下一阶段|不移动、不混入本阶段|`POST_WINDOW_RETAIN` + `UNKNOWN_DO_NOT_DELETE`|
