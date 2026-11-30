# 第四章 Counter / Verilator 实验环境，2026-11-29

本环境用于验证三个改进的作用机制：量化 SiLU 融合、ExactGather 直写 SPAD、软件流水线调度。**默认关闭观测，只在新建的 `GemminiThesisCountersSimConfig` 打开。** 不修改 Rocket、驱动、已有 FPGA 配置、ISA 编码或已有 counter 读写 ABI。现有 Gather v1 回归保留。

## 当前状态和验证范围

本地只做 Scala 编译、完整 SoC elaboration、firtool 静态检查、裸机 ELF 编译和分析器检查；不在本地运行 Verilator。实际 RTL 数值正确性、背压行为和性能结论，须等待 EDA 返回的日志。静态检查通过不能填写为仿真 PASS。

本次环境包括三个层次：

1. **计数器校准模块**：已知输入增量，检查窗口边界、清零和负向断言。
2. **完整 Rocket/Gemmini 的短用例**：128 B 读写校准，CPU/融合 SiLU，Gather 的四组，native 卷积的三组。真实 CPU 执行裸机软件，不以理想命令重放冒充软件发射开销。
3. **模型形状消费者**：从冻结推理轨迹提取 C2f/SPPF/Neck 的真实 I/J/K、尾块、B 槽及重载计划，运行对应 Gather→Matmul 消费者。它们**不是整个 C2f/SPPF 模块**，不包含其全部卷积、MaxPool、Resize 或整网。

模型形状用例使用确定性合成输入/权重、分支 stride=channels+9 和整数重标定压力数据，输出 INT32 以隔离激活。不能把其周期直接写成原网络对应模块的实际延迟；完整模块对照是后续实验层次。SiLU 用例使用原 Conv5 的 256 B LUT，输入覆盖全部中间码值及正负半值舍入。

## 改动位置

Gemmini 中的观察性连接：`Controller.scala`、`Scratchpad.scala`、`DMA.scala`、`ExecuteController.scala`、`LoopConv.scala`、`LoopMatmul.scala`。新增 `ThesisPerf.scala`；Chipyard 新增 `fpga/src/main/scala/zu19eg/ThesisCounterConfigs.scala`。

构建支持修复位于 `tools/stage/src/main/scala/phases/GenerateFirrtlAnnos.scala`：CIRCT 已将跨模块 `SourceAnnotation/SinkAnnotation` 内嵌在 `.fir`，外部 `.anno.json` 不再重复导出这两类注解，其他外部注解保留。否则 Make 同时加载 `.fir` 和追加注解文件会报 `More than one ... SourceAnnotation`。这只修正构建输入，不改 Rocket 或 Gemmini 的运算、队列和握手逻辑。静态检查必须覆盖 Make 使用的 `.fir`、外部注解、层次输出和 SRAM 替换流程，不能只检查 `.fir`。

已有 board config 的 `GemminiThesisPerfKey=false`，不会生成监测寄存器、跨模块观察线或打印。DMA 构造函数新增的名字参数仅区分仿真统计路径，默认值保留旧调用。测试只支持单 Gemmini，且禁止 Gemmini 内部 clock gate，以保持各模块窗口同一时钟。

## 在 EDA 上先运行计数模块校准

同步主仓库和 Gemmini 子模块的提交后，在 **Chipyard 根目录**执行：

```bash
export CHIPYARD="$PWD"
bash tests/thesis-counters/run-monitor.sh "$PWD/tests/build-thesis-monitor-20261129"
```

输出目录必须新建。脚本只在 EDA 调用 SBT 和 Verilator，启用断言，有超时，无重试。应看到 `THESIS_MONITOR_CHECK_END status=PASS`，同时负向 unmatched-end 触发指定断言。这里的模块测试不代表完整 SoC 校准通过。

## 编译完整 SoC Verilator 模拟器

这里生成 **TestHarness**，不是 FPGA `Zu19egHarness`，不运行 Vivado：

```bash
make -C sims/verilator SBT_PROJECT=chipyard_fpga \
  GENERATOR_PACKAGE=chipyard \
  MODEL=TestHarness MODEL_PACKAGE=chipyard.harness TOP=ChipTop \
  CONFIG_PACKAGE=chipyard.fpga.zu19eg \
  CONFIG=GemminiThesisCountersSimConfig -j4
```

生成的普通模拟器通常为：

```text
sims/verilator/simulator-chipyard.harness-GemminiThesisCountersSimConfig
```

`chipyard_fpga` 是 `build.sbt` 中包含 `fpga/src` 的 SBT 项目名，`fpga` 只是目录名，不是项目 ID。`GENERATOR_PACKAGE=chipyard` 指定已有的 `chipyard.Generator`；顶层显式使用仿真的 `TestHarness`。已有的 MemReq16/32 旧模拟器没有此观测，不可代用。配置保持 WS、DIM32、SPAD512 KiB、ACC128 KiB、MemReq32、ScalePipe、SiLU、ExactGather-SPAD，不启用 LayerMatmul。

## 完整 SoC 执行顺序

`firmware/` 是预编译且自带 SDK、源码、数据、几何和 SHA256 的裸机包。也可单独传输整个 firmware 目录，保持目录内容完整。以下假设已经安装在 tests/thesis-counters 下：

根仓库忽略 `*.elf/*.bin`，测试目录的 `.gitignore` 已仅为这些冻结测试输入增加例外；提交前用 `git status --short tests/thesis-counters` 确认包括 ELF 和数据。生成的 RTL 和编译中间文件不放进版本化测试目录。

```bash
python3 tests/thesis-counters/firmware/run_suite.py \
  --chipyard "$CHIPYARD" \
  --sim "$CHIPYARD/sims/verilator/simulator-chipyard.harness-GemminiThesisCountersSimConfig" \
  --suite calibration --seed 1 \
  --out "$CHIPYARD/tests/results-thesis-calibration-20261129"
```

校准通过后，分别使用新输出目录执行 `--suite quick` 和 `--suite extended`。quick 含校准、SiLU、Gather 尾块和两 tile 卷积；extended 含更多卷积 tile 和四个模型形状消费者。也可通过 `--test gather_tail__double` 单独执行一个 ELF；所有名字保存在 firmware/manifest.json。

如需在 EDA 重编 ELF，可用包内冻结源码和数据，不需要原模型路径或 NumPy：

```bash
python3 tests/thesis-counters/firmware/rebuild.py \
  --cc "$CHIPYARD/.conda-env/riscv-tools/bin/riscv64-unknown-elf-gcc" \
  --out "$CHIPYARD/tests/rebuilt-thesis-firmware-20261129"
```

重编后使用新目录中的 run_suite.py。旧包保持不变，新的 manifest 记录编译器和 ELF SHA256。

默认每个 ELF 的 host 超时为 3600 s、TestDriver 上限为 10^9 周期；每 60 s 打印一次宿主机进度。上限不是芯片频率，也不是性能结果。超时不自动判定 RTL 死锁，不重试、不改 seed、不自动改存储模型。程序在 `satp=bare` 的 M-mode 执行，不重现 Linux 页表或 HugeTLB。

运行器的进度检查只读取日志末尾 64 KiB，并显示末尾可见的 CPU cycle、PC、两次采样之间的模拟周期推进速率及日志字节数。`tail_marker=none_in_last_64KiB` 只表示末尾范围没有标记，不表示程序从未产生标记。结束后逐行提取全部计数和错误记录，避免将多 GB 的 Rocket 跟踪整体载入内存；每个用例还生成 `.diagnostic.json`。CPU 周期推进或窗口关闭均不能替代最终数值校验。

如果超时，先诊断现有日志，不直接扩大超时重跑：

```bash
python3 tests/thesis-counters/firmware/run_suite.py --inspect-log \
  tests/results-thesis-extended-long-v2-20261129/c2f80_consumer__dram.log
```

该命令只读日志，不启动模拟器、不修改结果，也不把未完成的测试判为 PASS。若最后硬件窗口已关闭但没有 `THESIS_TEST_END`，再用本次测试实际 ELF 的反汇编核对末尾 PC，区分比较、guard、摘要或其他软件阶段；不能沿用另一次运行的 PC 定位。`+verbose` 的大量逐指令输出和 CPU 对完整输出的逐字节校验/摘要都可能增加宿主机耗时，需要通过日志确认，而非仅凭 wall timeout 推断死锁。

每种模式独立启动模拟器，保持相同 seed 和存储模型。默认采用 Chipyard DRAMSim；`--no-dramsim` 是另一个明确的实验条件，不能与 DRAMSim 数据混为一批。每个工作负载的各模式 `.text` SHA256 必须相同，仅独立 selection 对象的模式初值不同；没有模式间的有意热缓存复用。操作本身造成的缓存差异属于本微基准条件，不推断为板端普遍速度。

运行器自动添加 `+verbose`，开启 `TestDriver.printf_cond` 控制的 Chisel 仿真打印，否则窗口快照不会输出。监控器在窗口结束时由 RTL `printf` 输出 `THESIS_METRIC`，由 Verilator 编译后的宿主机代码写入 stdout/stderr；运行器将两路输出合并到每个测试的 `.log`，分析器再生成 `summary.json` 和 `analysis.json`。这不经过被仿真 CPU 的 UART，也不通过 CPU 逐项读取 counter。`+verbose` 同时启用其他 Chisel 打印，原始日志可能包含 Rocket 执行跟踪，增加宿主机运行时间及日志大小；不能以宿主机耗时衡量加速器性能。

## 测量窗口和 Counter 定义

软件通过普通 `COUNTER_OP` 读取发出窗口标记：rs1=`0x5448504300000000`，rs2=`(id<<1)|end`。rs1 的原控制位均为零，不新增指令、不修改现有计数器配置。只有仿真观察这些标记。所有计数窗口均在实际 Gemmini 入口握手处开启/关闭，严格排除两个边界周期。

各数据窗口关闭前执行原有 accelerator fence 并作编译器/CPU 内存屏障。初始化、LUT 装载（单独窗口9）、打印、参考生成、校验、SPAD 回读均不计入数据窗口；SiLU 数据窗口包含相同输入的 MVIN，以及各自激活输出路径。窗口包括真实 Rocket 发射、分支和必要同步开销，不是阵列单元的纯运算周期。

| owner | 主要指标 |
| --- | --- |
| controller | 接受的命令、CONFIG0、RUN、A/B 非空 RUN、入口背压、控制器 busy |
| loopconv / loopmatmul | 队列头 RUN 接受、两个 configured 槽周期、展开的 A/B/D/EX/ST 指令 |
| normal_read / gather_read | 逻辑字节、Get 请求字节、D 拍数与字节、TL 背压 |
| normal_write / gather_write | 逻辑字节、A 拍字节 mask、确认及背压 |
| gather | 片段、metadata 满、SRAM 实际提交、writer 阻塞、与阵列在途/输入握手重叠 |
| acc_post | SiLU 输入行、缩放输入/输出行、输出阻塞和 LUT 配置块数 |

* `TL_requested_bytes` 对每个 Get 的 A 握手加一次 2^size；响应字节每个 D 握手加 min(2^size, beatBytes)，避免在多拍响应中重复累计整笔请求大小。写流量按实际 A.mask 的 PopCount 计数。
* TL 指标是 Gemmini DMA 客户端边界流量，不是 DDR 引脚流量；下游缓存/合并会改变 DDR 访问。
* `array_inflight_overlap_cycles` 是 Gather 有在途工作且阵列存在有效 ROB tag 的周期，并不等于所有 PE 在计算。
* `spad_commit_and_array_input_cycles` 是 Gather 实际 SRAM 提交与 mesh 请求接受同周期。它是更严格的推进事件，但 mesh 请求可能含 preload，不能称为 MAC 利用率。
* configured 槽表示 Loop 模块当前状态，不替代最终输出完成。程序完成仍以完整 fence 和结果校验为准。
* SiLU 行计数是硬件行事务数，不能乘 DIM 后直接当作任意尾块的有效元素数。
* 新监测独立于现有 8 个可编程 counter，64 bit 累计，溢出断言；不占旧 counter 事件编号。

## 对照与自动检查

* SiLU：相同整数量化/LUT 语义的 CPU 路径与融合路径。CPU 路径回写 INT32 再查表，融合路径回写 INT8；单独报告 LUT 装载成本，不把它默认为零。
* Gather：`dram/spad` 使用相同串行流程，隔离中间访存；`serial/double` 使用相同 A 交替、B 装载和 RUN 几何，只有中间等待不同。
* LoopConv：`conv_baseline` 每 tile Store/Norm；`conv_hoisted` 每层 Store/Norm；`conv_reuse` 再保持显式 B1、后续 B=NULL。三种均保持相同几何，不增加 tile fence，只在末尾 drain。

分析器检查窗口和计数完整性、128 B 校准、读请求/响应字节一致、写 mask 与逻辑字节一致、SiLU 行数、RUN 数、B 重载数、Gather 提交量、最终输出及 padding/guard。serial/double 必须保持工作量一致。最终 reference 和 SPAD shadow 在宿主机生成，ELF 中携带，CPU 在测量后逐字节校验。

**总周期变长或 overlap=0 也是有效实验结果**，分析器不会把“不加速”当成故障。只有数值、协议、计数契约不成立才失败。`analysis.json` 给出模拟周期，不把宿主机 wall time 写成推理延迟。

收集并回传 `summary.json`、`analysis.json` 和原始 `.log`。正式实验再增加 seed、存储延迟/背压条件和 workload 尺寸覆盖；本包不是完整第四章消融结论，也不是第五章端到端部署验证。

## 本地构建/复核入口（不执行 Verilator）

源工作区 `tools/thesis_counters` 提供 prepare.py、check_static.py、build_firmware.py 和 install.py。prepare 生成 overlay/source.patch/manifest，安装器先校验原文件 SHA256，保护已有改动；`--apply` 才写入，不 git add/commit，不清理生成目录。完整编译和 firtool 日志在发布包的 static-check/ 中归档。
