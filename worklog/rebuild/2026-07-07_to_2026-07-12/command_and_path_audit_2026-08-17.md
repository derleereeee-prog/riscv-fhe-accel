# 编译/仿真/结果路径审计

审计日期：2026-08-17。这里只验证命令引用的路径和文件是否存在，不重新运行仿真，不改变 dirty Ara 工作树。

## 现状检查

| 引用 | 当前状态 | 说明 |
|---|---|---|
| `/usr/riscv64-linux-gnu` | PRESENT | sysroot 存在 |
| `/usr/lib/llvm-18/bin/llvm-objdump` | PRESENT | 报告命令可解析 |
| `/usr/lib/llvm-18/bin/llvm-strip` | PRESENT | 报告命令可解析 |
| `/home/derleere/gem5.opt` | PRESENT | gem5 可执行文件存在；仍需确认 binary/config 版本 |
| `external_repos/ara/config/2_lanes_512.mk` | PRESENT | 当前未跟踪配置文件，必须纳入快照 |
| `external_repos/ara/apps/bin/fhe_*` | PRESENT | 当前存在大量阶段及后续 ELF，不能仅按文件名判断日期归属 |
| `external_repos/ara/hardware/build/verilator/Vara_tb_verilator` | PRESENT | 构建产物存在，但其 RTL 依赖 dirty |
| `/tmp/verilator-root` | MISSING | 文档中的仿真命令当前不能原样重跑；这是环境缺口，不是结果失效证据 |

## 命令族

1. app 编译：在 `external_repos/ara/apps` 执行 `make bin/<app> config=2_lanes_512`，并显式传入 `PYTHON`、`RISCV_CC`、`RISCV_OBJDUMP`、`RISCV_STRIP`。该命令依赖 app 的 `script/gen_data.py`，会刷新 `data.S` 和 `.o`，所以不能在归档目录直接执行。
2. RTL 仿真：在 `external_repos/ara/hardware` 执行 `VERILATOR_ROOT=/tmp/verilator-root app=<app> make simv config=2_lanes_512 veril_path=/usr/bin`。当前缺少 `/tmp/verilator-root`，且 Ara RTL dirty；只能在恢复工具链接并冻结 RTL 后重跑。
3. gem5：`/home/derleere/gem5.opt -d results/... gem5-model/main.py ...`。结果目录存在，但需将 `gem5-model`、ELF、参数和 `config.ini/config.json/stats.txt` 一起绑定，不能只搬 `stats.txt`。

## 迁移前阻塞项

- 不能把当前 `apps/bin` ELF 直接当作 07-07—12 的历史构建物；同目录已混入 07-13 及以后 ELF。
- 不能移动 `data.S`/`.o` 后再依赖旧日志重建；必须先记录生成命令和哈希。
- `/tmp/verilator-root` 缺失，需单独恢复或建立可追踪的工具链快照；恢复后只做验证性重编译，不覆盖现有产物。
- 所有上述对象继续保持 `UNKNOWN_DO_NOT_DELETE`；本步骤不执行移动、覆盖或删除。

## 复现命令 dry-run

已对 `make -C external_repos/ara/apps -n bin/fhe_barrett config=2_lanes_512 ...` 做 dry-run。命令确实使用 `clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu`、`-march=rv64gcv_zfh_zvfh`、`-DNR_LANES=2`、`-DVLEN=512`，并从 `fhe_barrett/data.S` 生成对象再链接 ELF；命令末尾会删除中间 `.o`，因此归档前不能把“重建一次”当作无损验证。

已对 RTL `make -C external_repos/ara/hardware -n simv ...` 做 dry-run，入口为 `build/verilator/Vara_tb_verilator -l ram,.../apps/bin/fhe_barrett,elf`。Makefile 同时报告 PATH 中缺少 `questa-2021.3`，但 Verilator dry-run 仍能解析；该 warning 及 dirty RTL 都必须记录在复现环境中。

## 隔离重建尝试

在 `/tmp/ara2-rebuild-g8Ay9Y` 只复制 `Makefile`、`common`、`fhe_barrett` 和配置文件后执行真实编译，返回 `RC=2`。失败原因是 Ara app Makefile 还隐式依赖 Ara 根目录的 `config/`、`riscv-tests/isa/Makefrag` 和 Git 根路径；这证明“只搬 app 目录”不能形成可复现单元。临时目录随后保留作失败证据，仓库原件未被修改。

## 时间戳交叉检查

示例：`fhe_barrett/main.c` 的当前 mtime 为 2026-07-08，阶段日志为 2026-07-09；但当前 `apps/bin/fhe_barrett` mtime 为 2026-08-10。由此可见，当前 ELF 不能凭路径或文件名直接证明是 07-09 运行所使用的 ELF。其他 app 必须同样处理；在没有运行时 ELF 哈希/构建日志绑定前，生成物保持 UNKNOWN。
