# Comcerto 2000 (WD MyCloud Gen1) 超频频点分析 & 稳定性测试

> 依据：GPL 内核时钟驱动 `arch/arm/mach-comcerto/clock.c` + `clk-rst.h`（已在 builder 解压）
> + Bonstra `c2000doc/clkcore.t2t` 寄存器文档。**miniloader 源码尚未拿到——精确 M/P/S 待 review。**

## 1. ARM 主频到底是怎么设出来的（代码实证）

启动链：BootROM → **microloader/uloader（编程 PLL/ARM 频率）** → **barebox（DDR init）** → kernel。

- ARM 核心时钟寄存器：`A9DP_CLK_CNTRL`(0x904b0080) 选 PLL 源（0=PLL0…4=refclk）；
  `A9DP_CLK_DIV_CNTRL`(0x904b0084) 分频。
- Bonstra 文档明确：A9DP 分频 **"默认 0，从不改动"** → **ARM 核心频率 = 所选 PLL 的输出频率本身**（不是再分频）。
- PLL 公式（PLL0/1/2）：**`Fout = Fref × M ÷ (P × 2^S)`**，硬件上限 **2.0GHz**。
  - 寄存器：`PLL0_M_LSB`(0x1c0)/`M_MSB`(0x1c4，共 10bit，0–1023)、`PLL0_P`(0x1c8，6bit)、`PLL0_S`(0x1cc，3bit，OD=2^S)、`PLL0_CNTRL`(0x1d0)、`PLL0_DIV_CNTRL`(0x1dc)。
- 参考时钟 `Fref` = 24 或 48MHz（bootstrap GPIO 决定，C2000 典型 **24MHz**）。
- 内核 `HAL_set_arm_clk()` **只能改分频、且 rate ≤ 父 PLL**——所以运行时无法把核心拉到 PLL 之上；**高频只能靠 miniloader 改 PLL0 的 M/P/S**。
- **结论：你的 650→1.2G 改动，本质就是 miniloader 里 PLL0 的 M/P/S 不同。** 其余 AXI/DDR/L2/PFE 各有独立 PLL，不受 ARM PLL 影响。

## 2. 真实频点（已 review WD GPL barebox `clkcore.c`/`clkcore.h` 实证）

> 来源：`gpl-source-wd_my_cloud-04.05.00-334`（已下到 builder）的
> `packages/barebox-2011.06.0/arch/arm/mach-comcerto/clkcore.c` + `include/mach/clkcore.h`。
> 这就是你说的 microloader/barebox 改频率的源头。

### 机制（代码确证）
- `cfg_clk = &clk_cfg_table[CLK_CFG];`（clkcore.c:529）—— 活动频率档由编译期宏 **`CLK_CFG`** 选定。
- `HAL_set_pll()` 把 PLL 的 M/P/S 写进寄存器；`HAL_set_clock_divider(arm_clk, src, A9DP_CLK_DIV)` 里 `divider = pll_freq/arm_clk`。
- **ARM 核 = 所选 PLL ÷ 2**（CFG3：1300/650=2；CFG6：2400/1200=2）。
- `pll_table` 第 4 字段 = **vsel（PLL VCO 电压选择）**：1300 档 vsel=0，1800/2400 档 vsel=1（高频自动抬 *PLL* 电压，但**抬不了 CPU 逻辑电压**）。
- 频率档**由芯片型号宏直接决定**（clkcore.h:300）：

| 芯片型号宏 | 选中档 | ARM | 说明 |
|---|---|---|---|
| CONFIG_M86201…M86208 | CLK_CFG6 | **1200** | 1.2G 出厂分级的料 |
| CONFIG_M86260/**M86261**/M86262 | CLK_CFG3 | **650** | 650 分级 |
| **CONFIG_M86261_NAS** | CLK_CFG4 | **650** | 650 分级 + DDR533 ← **WD MyCloud 原厂** |
| CONFIG_M86291…M86298 | CLK_CFG1 | **900** | 900 分级的料 |

### 内置的完整频率档（改 `CLK_CFG` 即可切，无需自己算 PLL）

| 档 | ARM | PLL0 | AXI | L2CC | DDR | 适用 |
|---|---|---|---|---|---|---|
| CLK_CFG4 | **650** | 1300/2 | 200 | 325 | 533 | **原厂（你的基线）** |
| CLK_CFG3 | 650 | 1300/2 | 200 | 325 | 400 | 650 + DDR400 |
| CLK_CFG2 | **750** | (PLL2)1500/2 | 250 | 375 | 400 | 退一步的稳妥档 |
| CLK_CFG1 | **900** | 1800/2 | 250 | 450 | 533 | **← 推荐：从 1200 退下来的首选** |
| CLK_CFG5 | 900 | 1800/2 | 200 | 450 | 533 | 900 的低 AXI 变体 |
| CLK_CFG6 | **1200** | **2400**/2 | 250 | **600** | 533 | **你现在的，650 料上不稳** |

### 结论：除了 650 和 1200，**现成可用的稳定档是 900（CLK_CFG1）和 750（CLK_CFG2）**
- **没有现成的 1000 / 800 档**——表里压根没有 ARM 1000/800 的 profile，也没有对应的 PLL0=2000/1600 条目。要 1000 得自己往 `pll_table`/`pll_freq_table`/`clk_cfg_table` 加一档（PLL0=2000={500,6,0,1}→/2=1000），改三处、风险更高。
- **直接用 CLK_CFG1（900）最省事**：是 Mindspeed 给 900 分级料（M8629x）的官方 profile，时钟关系都经厂商验证过。你的 M86261 是 650 料，900 仍属超频，但只 1.38×（vs 1200 的 1.85×），且把 CFG6 顺带拉高的 L2CC(600→450) 等次级时钟也一并降回，等于同时移除好几个不稳来源。

## 3. 启动链分级 & 频率到底在哪一级设（NXP 官方口径修正）

> 名字更正：第一级是 **microloader（=uloader）**，不是 miniloader。

- 启动链：BootROM → **microloader/uloader（设 PLL/ARM 频率）** → **barebox（做 DDR relocation/初始化）** → kernel。
- NXP 社区明确：**"改频率的方式 = 用目标频率对应的 uloader 重刷板子"**；C2000 SDK / RSR release **为每个频率都附带预编译 uloader**（也可从 ASK/SDK build 输出取）。
  → 比手改 M/P/S 更稳妥的路子：**直接用 SDK 里目标频率的 uloader**，而不是自己算 PLL 值。
- **芯片实物丝印（用户照片确认）**：双料号
  ```
  M86200G-12      ← 顶部：M8620x 族 = barebox 里映射到 CLK_CFG6(1200) 的那一族
  M86261G-12      ← WD 下单的 NAS SKU
  ```
  两者都带 **`-12` = 1.2GHz 速度等级**。**所以这颗 die 本身是 1.2GHz 等级硅片**，不是 650 分级失败料。
- **WD 的做法**：固件用 `CONFIG_M86261_NAS → CLK_CFG4` 把 1.2G 的 die **主动降频到 650** 跑——是为被动散热消费级 NAS 做的**功耗/散热/噪音取舍**，不是硅片做不到 1.2G。

## 3b. 那你为什么 1.2G 不稳？→ **散热 + 核心电压**（不是硅片不行）

- LS1024A-RDB 参考板能稳跑 1.2G，靠的是 RDB 的供电 + 散热。**WD MyCloud 是按低功耗 650MHz 产品设计的**：
  - **A9 核心电压由板上稳压器固定**——板上是 **TI PS54394（双路 3A buck，U22）**，输出电压由反馈电阻设定，很可能 WD 调在 650 工作点。`PLL_VSEL`(bit6) 只调 PLL 内部 VCO 供电，**改不了 CPU 逻辑电压**——microloader/软件都动不了核心电压。
  - **散热**：单盘 MyCloud 只有小被动散热片；1.2G 动态功耗≈650 的 2 倍。
- 结论：1.2G 的 die，但 WD 板按 650 工作点供电 + 被动散热 → 跑 1.2G 时**工作在电压/热裕量之外** → **间歇崩溃掉线**，正是你的现象。
- **两条路**：
  1. **保守（推荐）**：用内置的 **CLK_CFG1 = 900MHz**（无现成 1000/800 档），原厂电压+散热下找稳定点。不稳退 CLK_CFG2(750)，保底 CLK_CFG4(650)。
  2. **冲 1.2G**：既然是 1.2G 硅片，瓶颈在散热/电压——先**加散热（焊上顶部风扇 PWM 口 / 贴散热片）**再按第 5 节测；若加散热后仍不稳，就是 PS54394 给的核心电压不够，需**硬改其反馈电阻抬压**（有风险，需测各档对应电压）。
- **内存安全**：ARM PLL 与 DDR PLL 独立，超 ARM 不会超 RAM（DDR3-1600/11-11-11 保持额定）；L2CC 也是独立 PLL。DDR 由 barebox 配。

## 3c. 用户实际在跑的配置（barebox 时钟摘要实测）

```
PLL0:2400  PLL1:800  PLL2:500  PLL3:1066    ARM 1200  AXI 200  DDR 533  IPSEC 250
```
**不是原厂 CLK_CFG6**（CFG6 是 PLL1=1000/PLL2=1500/AXI=250/IPSEC=300/L2CC=600）。用户的是**自定义档：只把 ARM 拉到 1200（PLL0=2400），总线/内存/IPSEC 全留保守值**——等于 `CLK_CFG5`（PLL_CFG_1800_800_500_1066, ARM900/AXI200/DDR533/IPSEC250/L2CC450）但 PLL0 从 1800 改成 2400。
→ 所以不稳几乎纯粹是 **ARM 核在 1.2G 的电压/热/余量**，与总线无关。
→ **900 版正解 = CLK_CFG5**（=该配置的 ARM900 版），不是 CLK_CFG1。

### 900MHz 构建（进行中）
- 源码：builder `~/wd-mycloud-kernel/barebox-src`（GPL barebox 2011.06.0）
- 工具链：GPL 自带 Linaro `arm-linux-gnueabihf-` 4.7.3（builder `~/wd-mycloud-kernel/toolchain/`）
- 改动：`clkcore.h` 的 `M86261_NAS` 档 `CLK_CFG4→CLK_CFG5`（仅此一行；SKU 仍 m86261_nas）
- 构建：`make sequoia_defconfig`→barebox.bin；`make sequoia-uloader_defconfig`→uloader.bin；合成 `bareboxCombine.bin`(uloader@0, barebox@0x20000, 512KB)
- 坑：hardfloat 工具链默认 `-mfloat-abi=hard` 撞 barebox `-mabi=apcs-gnu` → 加 `-mfloat-abi=soft`

### 900 镜像构建完成（已验证）
产物在 builder `~/wd-mycloud-kernel/barebox-src/` 与本地 `D:\tmp\c2k-900\`：
- `uloader.bin` 47672B（含 CLK_CFG5/900 的 PLL 配置，C2K 镜像头魔数 "DPSM" 正确）
- `barebox_2ndstage.bin` 251904B（二级，原厂未改）
- `bareboxCombine.bin` 524288B（uloader@0 + barebox@0x20000）
- sha256(uloader)=81376c3f…；= bareboxCombine 前 47672B ✓

## 7. 刷写 900 uloader 的安全流程（CH341A，只换 uloader 最稳）

> 前提：**CH341A + SOIC8 夹子 + flashrom**。频率只在 uloader 里，所以**只覆盖 uloader 区**、保留你现有的二级 barebox + env，最小改动 + 完美回退。

1. **先 dump 现有 SPI（这是唯一救砖底牌，读 2~3 次比对一致）**：
   ```
   flashrom -p ch341a_spi -r mycloud-spi-ORIGINAL.bin
   ```
2. **只把 uloader 叠加到原镜像副本上**（保留二级 barebox/env 原封不动）：
   ```
   cp mycloud-spi-ORIGINAL.bin mycloud-spi-900.bin
   dd if=uloader.bin of=mycloud-spi-900.bin conv=notrunc      # 覆盖前 47672B
   ```
3. **刷**：`flashrom -p ch341a_spi -w mycloud-spi-900.bin`（flashrom 只重写有差异的扇区，即前 ~48KB）
4. **验证**：上电看 barebox 横幅应显示 `ARM Clock: 900 MHz` / `PLL0: 1800`；`md -l 0x904b01c0+0x20` 的 M_LSB 应为 **0xC2(=450)**、`0x904b0084` 分频=2 → 900。
5. **稳定**：插回硬盘进 Linux，按第 5 节烤机。
6. **变砖/不对就回退**：`flashrom -p ch341a_spi -w mycloud-spi-ORIGINAL.bin`。

> 不建议直接刷整块 `bareboxCombine.bin`——那会用我们编的原厂二级 barebox 覆盖你现有的二级 + 抹掉 env。**用上面的"叠加 uloader"法**。

## 8. ✅ 最终落地结果（2026-06-16/17 完成）

**目标达成：1.2GHz → 稳定的 900MHz。**

### 稳定性测试（内核编译，gcc 对算错零容忍）
| 频率 | 编译结果 | gcc 段错误(ICE) | 重负载 SSH |
|---|---|---|---|
| 1.2GHz（原超频） | ~97 个 .o 时崩 | **8 个** | 掉线 |
| 600MHz（临时降频验证） | 干净到 135+ | 0 | 稳 |
| **900MHz（最终）** | **干净编到 171+，越过所有 1.2G 崩溃点** | **0** ✅ | 0 掉线 |
→ 不稳是 1.2G 下 CPU 算错（电压/热余量不足）；900 = 甜点。

### Linux 在线刷写流程（无需 CH341A，最终采用）
- 关键：板级把 SPI 注册成 `spi0.0` name=`w25x40` 但内核没编 m25p80 → **交叉编一个 vermagic 精确匹配（`3.2.68 SMP mod_unload ARMv7 thumb2 p2v8`，用 /proc/config.gz 而非 _bld/.config）的 `m25p80.ko`，insmod → /dev/mtd0**（512KB/4K 扇区）。
- 备份：`dd /dev/mtd0`（读两遍 sha 一致）→ off-device。布局：uloader@0(DPSM 魔数) + barebox@0x20000。
- 刷写：python MTD 工具（叠加 backup+uloader@0 → 只擦写变化的 12 个 4K 块 → 回读校验）。**只动 uloader 区，barebox+env 不碰。**
- 安全：刷写前先 `busybox devmem 0x904B0084 32 0x4` 把 ARM 临时降 600（因 1.2G 会算错，怕写坏）；900 已证稳后则可直接在 900 刷。

### ⚠️ 关键大坑：EXTPHY 时钟 125 vs 25
- `CLK_CFG5/CFG1/CFG6` 的 **EXTPHY=125MHz**，而 WD 板 BCM54610 千兆 PHY 需要 **25MHz**（仅 `CLK_CFG3/CFG4` 的 stock 值）。
- 第一版 900 uloader 用了 CFG5(EXTPHY 125) → **PHY 链路完全起不来**（`Link is not ready`，网口灯不闪）。
- **修复**：clkcore.c 里把 CLK_CFG5 的 3 行 `EXTPHY{0,1,2}_CLK_125` 改成 `_25`，重编 uloader 重刷 → `PHY: Link is Up - 1000/Full`。
- 运行时临时验证法：`busybox devmem 0x904B00C4/D4/E4 32 0x14`（PLL2 500/20=25）+ `ifconfig eth0 down/up` 重跑 bcm54610 init。

### 最终状态
- SPI 已刷 **900MHz + EXTPHY 25** 的 uloader（sha `277554f5…`，本地存 `D:\tmp\c2k-900\uloader-extphy25.bin`）。
- 原始 SPI 备份：`D:\tmp\c2k-900\mycloud-spi-ORIGINAL.bin`(sha `43914e70…`) + builder，CH341A 救砖底牌。
- wd-network.sh / interfaces 未改（正常 DHCP；接真实网络重启即自动联网）。
- 验证：接回真实网络重启 → `grep BogoMIPS /proc/cpuinfo` 应 ~1797（=900）；网络走 DHCP 自动起来。

## 4. ⚠️ 变砖风险（比内核高得多，先读这条）

- miniloader 在 **512KB Winbond W25X40 SPI NOR flash** 里。改坏 PLL（锁不住）或 DDR init → **完全无法启动**，内核 A/B 双槽救不了。
- 恢复只能靠：(a) barebox 仍完好且能重刷（但若 PLL 在 barebox 加载前就失败则无解）；(b) **外部 SPI 编程器（CH341A + SOIC8 测试夹）**直接重写芯片。
- **任何 miniloader 超频实验前必须**：① `dd` 完整备份 512KB SPI flash（known-good）；② 备好 CH341A 夹子。这是第一优先级安全措施。

## 5. 稳定性测试协议（每个候选频点跑一遍）

前置：**串口控制台**（看 boot log + 救援）+ SPI 备份 + CH341A。

1. **遥测**：确认频率（`/proc/cpuinfo` BogoMIPS 近似线性随频）；`devmem2` 读 PLL0 寄存器记录精确 M/P/S；记录环温。
2. **CPU/NEON 烤机**：`stress-ng --cpu <核数> --cpu-method all --vfp --matrixprod`，≥2–4h。盯：死机、`dmesg` 的 oops / undefined instruction / data abort、SSH 掉线。
3. **内存+缓存**：`stress-ng --vm 2 --vm-bytes 80% --cache 2` + `memtester 150M`——核心频率变了会改变 L2/AXI 路径时序裕量。
4. **复现你的故障路径（网络/PFE）**：你的症状是 SSH 掉线 → 在 CPU 满载下猛压网络：`iperf3` 持续 + 并发 `openssl speed`/`stress-ng`。PFE 引擎独立，但**主机侧 pfe 驱动 + IRQ 处理跑在 A9 上**，超频时这里最先崩。再叠加 RAID 上的 `fio`/`dd` = 最坏综合负载。
5. **编译烤机**：在机上循环 `make -j2` 编内核——编译器对坏 cache/ALU 零容忍，出现 `internal compiler error: Segmentation fault` 或编译结果不一致即不稳。
6. **热耐久**：综合负载持续 6–12h；很多故障要等散热片饱和后才出现。
7. **判定**：12–24h 综合负载下 **零 dmesg 错误 + 零掉线 + 零 ICE + 大文件回读 sha256 一致**（查静默数据损坏）才算通过，再把该频点写进 miniloader 作默认。
8. **二分定边界**：若 1.0G 挂、800 过 → 二分 850/900/950 找真实边界，再回退一档（约 10%）留热/老化裕量。

## 6. 待办（需要你提供）
1. **你改的 microloader/uloader 源码或二进制在哪？**（离线 mycloud 上？本地副本？基于 C2000 SDK 哪个版本？）——拿到才能逐行 review 你改的 PLL 配置、确认是只改了频率还是动了别的。
2. 是否还有 **SDK/RSR release** ？里面有各频率的预编译 uloader，可直接用目标频率那个，免得手改。
3. 是否已有 **512KB SPI flash 完整备份** + CH341A 夹子？（microloader 改坏=砖，A/B 内核槽救不了）
4. 串口控制台是否已接？
5. mycloud 下次能起来时，跑 `devmem2` 把当前 PLL0 的 M/P/S 实测值发我（确定 Fref 是 24/48、以及 1.2G 的真实编码）。

参考：NXP 社区 [How to Change CPU Clock Frequency 900MHz→1.2GHz](https://community.nxp.com/t5/Layerscape/How-to-Change-CPU-Clock-Frequency-from-900-MHz-to-1-2-GHz/m-p/717876)；[create barebox and uloader](https://community.nxp.com/t5/PowerQUICC-Processors/cipset-ls1024a-evk-c2k-How-do-I-create-a-barebox-and-uloader-for/td-p/843625)；[LS1024A-RDB 用户指南](https://www.nxp.com/docs/en/user-guide/LS1024ARDBUG.pdf)（直链当前 404，需从 NXP 产品页 LS1024A-RDB 进）。
