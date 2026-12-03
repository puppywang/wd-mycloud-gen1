# Artifacts — WD MyCloud Gen1 (Comcerto C2000) 超频到 900MHz

本目录是把设备调到稳定 900MHz 过程中产生的有价值产物归档。设备：WD MyCloud Gen1，芯片 M86200G-12/M86261G-12，barebox 2011.06。

## 关键二进制

| 文件 | 说明 | sha256(前16) |
|---|---|---|
| `mycloud-spi-ORIGINAL.bin`（**不在仓库里**） | **整片 512 KB SPI 备份，救砖用的最后手段**。内容是原始状态：用户自定义 1200 MHz 配置的 uloader + barebox + env。因为 env 里有设备序列号和原厂 MAC，只保存在本地被 git 忽略的 `private/` 目录。恢复方法：用 `flashcp` 或 python 写回 /dev/mtd0，或者用 CH341A 写整片。 | `43914e700f185d49` |
| **`uloader-900-extphy25.bin`** | **最终可用的 900MHz uloader**（CLK_CFG5 + EXTPHY 改 25MHz）。已刷入设备并验证。47672B，C2K 镜像头 "DPSM"。 | `277554f56a8f2f6e` |
| `uloader-900-extphy125-BUGGY.bin` | 第一版 900 uloader（EXTPHY=125MHz）→ **千兆 PHY 链路起不来，勿用**，仅留档对比。 | — |
| `bareboxCombine-extphy125.bin` | 第一版的 uloader+barebox 合成 512KB（同样 EXTPHY125，留档）。布局：uloader@0 + barebox@0x20000。 | — |
| `barebox_2ndstage.bin` | barebox 二级镜像（251904B，原厂未改，不含频率配置）。 | — |
| **`m25p80.ko`** | **vermagic 精确匹配运行内核的 SPI NOR 驱动模块**（`3.2.68 SMP mod_unload ARMv7 thumb2 p2v8`）。`insmod` 后出 `/dev/mtd0`(512KB) 即可在 Linux 里 dd 备份/刷写 SPI，无需 CH341A。 | `eb4adce056e9de11` |

## 源码（整理后的位置）

原来放在 `artifacts/src/` 下的文件已经挪走：

| 原文件 | 现在的位置 |
|---|---|
| `clkcore.c` / `clkcore.h` | barebox 源码已完整收进仓库：[`../barebox/arch/arm/mach-comcerto/`](../barebox/arch/arm/mach-comcerto/)，其中已含 EXTPHY 125→25 修复。M86261_NAS→CLK_CFG5（900 MHz）的映射做成了补丁 [`../patches/barebox/0001-sequoia-select-CLK_CFG5-900MHz.patch`](../patches/barebox/)。两个变体都用 `scripts/build-uloader.sh` 构建。 |
| `clock.c` / `clock.h` / `clk-rst.h` | [`../docs/reference/linux-3.2/`](../docs/reference/linux-3.2/)：3.2 内核 `arch/arm/mach-comcerto/` 的时钟驱动和寄存器定义，作参考用（寄存器地址、PLL 公式）。 |
| `running-proc-config` | [`../docs/reference/linux-3.2/running-proc-config`](../docs/reference/linux-3.2/)：**旧 3.2.68 内核**的 `.config`，取自 /proc/config.gz，THUMB2=y。只在给 3.2 编匹配模块（如 m25p80.ko）时有用；6.2 的配置在 [`../configs/`](../configs/)。 |

## 速查

- **PLL/频率公式**：ARM 核 = 所选 PLL ÷ 2；PLL = 24MHz × M ÷ (P × 2^S)。寄存器基址 `COMCERTO_APB_CLK_BASE=0x904B0000`。
  - PLL0 M_LSB `0x904B01C0` / M_MSB `0x1C4` / P `0x1C8` / S `0x1CC`；A9DP 分频 `0x904B0084`；EXTPHY0 DIV `0x904B00C4`。
- **900 配置**：PLL0=1800 (M=450,P=6,S=0)，A9div=2 → ARM 900。BogoMIPS≈1797。EXTPHY DIV=0x14(=20) → PLL2(500)/20=25MHz。
- **在线刷写**：`insmod m25p80.ko` → `/dev/mtd0` → 叠加(备份+uloader@0) 擦写前 12 个 4K 块 + 回读校验。刷前可 `busybox devmem 0x904B0084 32 0x4` 临时降 600 求稳。
- 详见 [`../docs/OVERCLOCK-REVIEW.md`](../docs/OVERCLOCK-REVIEW.md)。
- 注意：`m25p80.ko` 只适用于旧的 3.2.68 内核。现在跑的 6.2 内核还没有暴露 `/dev/mtd*`（DTS 里虽然有 `hs_spi` 节点，但 `/proc/mtd` 是空的）。要在线刷 SPI，得先在 6.2 里把 SPI NOR 驱动起来，或者用 CH341A。
</content>
