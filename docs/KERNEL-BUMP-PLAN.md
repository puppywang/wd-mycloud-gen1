# WD MyCloud Gen1 (Comcerto 2000 / sequoia) 内核 Bump 计划

> 现状：Linux 3.2.68 #3（2021 自编，Linaro GCC 4.7），Debian 8 jessie / armhf 用户态
> 目标：在保证**可恢复 + 板载千兆网卡可用**的前提下，把内核尽量往新版本 bump

---

## 1. 设备实测现状（已通过 ssh 确认）

| 项目 | 实测值 | 影响 |
|---|---|---|
| SoC | Comcerto 2000 EVM，双核 Cortex-A9 (ARMv7), VFPv3+NEON | 无 mainline 支持，全靠厂商 BSP |
| 内存 | 256MB（可用 232MB） | **硬约束**，新内核必须精简 |
| 内核 | 3.2.68，`CONFIG_ARCH_COMCERTO=y` | 厂商 SDK 基线 |
| 页大小 | **4K**（PAGESIZE=4096） | ✅ 已兼容标准 Debian armhf，64K 页的坑你已趟过 |
| 用户态 | Debian 8 jessie，armhf | 内核 ABI 不能破坏它 |
| 启动方式 | **barebox** 加载 legacy uImage（magic 0x27051956），load/entry **0x0f008000** | mkimage 参数必须保持一致 |
| 内核存放 | sda5=kernel(100M) / **sda6=备份内核「Not used」**（raw uImage） | ⚠️ 刷坏 sda5 **不会自动**回退 sda6 |
| 启动脚本 | sda7=barebox 主配置 / sda8=备份配置（`satapart … 5 …` + `bootargs=`，`boot_k1m1`=kernel1+md1） | 改启动逻辑的入口；sda7 坏了才用 sda8 |
| rootfs | md1 = RAID1(sda1+sda2)，ext3，`root=/dev/md1` | |
| 磁盘 | rootfs 22G 用 3.3G；/data 2.7T | 空间充足，可板上编译 |
| **网络** | **PFE 包处理引擎**（`pfe.ko` 371KB + 固件 `class/tmu/util_c2000.elf`，版本 `pfe_nas_2_00_3`） | ⚠️ **最大拦路虎**，见下 |

### 真正的难点：PFE（Packet Forwarding Engine）
板载千兆网卡**不是普通 MAC**，所有流量都走 Comcerto 的 PFE 协处理器：一个 out-of-tree 驱动 `pfe.ko` + 三个二进制固件 blob（eSi-RISC ISA，无公开文档）。`pfe.ko` 与固件版本**强耦合**，且大量使用旧内核 API（DMA、netdev、of）。**内核能不能 bump 成功，90% 取决于 PFE 驱动能否在新内核上跑起来。**

---

## 2. 三条可行路线（这是你"找不到下载地址"的答案）

### 路线 A —— Google Fiber GFRG200 内核 4.1 ✅【推荐：最新且保留网络】
- **源码就在这里**（可直接 clone，不是失效链接）：
  ```
  git clone https://gfiber.googlesource.com/kernel/mindspeed
  cd mindspeed && git checkout newkernel-4.1     # 还有 newkernel_dev 分支
  ```
- GFRG200 与你的设备**同款 Comcerto 2000**，Google 把厂商 PFE 驱动 + 板级支持移植到了 **Linux 4.1**，且**保留了 PFE 固件方案 → 板载网卡可用**。
- 代价：板级文件是 GFRG200 的（`arch/arm/mach-comcerto/`），需移植到 WD 的 `sequoia` 板（改内存映射、load addr、分区、PFE 固件变体）。

### 路线 B —— 社区已验证的 3.19.3【最低风险，作为跳板/兜底】
- WD 社区有人在**同款 sequoia 板**上把 3.2 → **3.19.3** 跑通，SATA / USB / SMP / **PFE 网络全部工作**（用了 Bitdefender BoxV2 的 C2000 补丁改板级 include + load addr）。
- 适合作为"先把构建→刷写→启动→回滚闭环跑顺"的第一个落地版本，再向 4.1 推进。
- 已知坑：各版本间 ARM GIC 中断控制器 API 变化大；PFE 网卡初始化要正确传模块参数（busybox 的精简 modprobe 会吞掉参数）。

### 路线 C —— Bonstra linux-ls1024a 6.1【最新但暂不可日用】
- `https://github.com/Bonstra/linux-ls1024a` (分支 `ls1024a`)：用现代框架（device tree / common clock / pinctrl / PHY）**从头重写** LS1024A（=Comcerto 2000 的 NXP 改名）支持，基于 **Linux 6.1**。
- ✅ 已工作：双核 SMP、USB3、SATA、I2C/SPI、PCIe、cpufreq、watchdog。
- ❌ **PFE/板载千兆网卡明确不工作**（"blob-less PFE" 未完成），且 NAND/DMA/crypto 也没好；目标板是 **QNAP TS-x31 不是 WD**。
- 结论：作为 NAS **现在不能日用**（没板载网卡）。除非你接受 **USB 网卡**上网，否则只能观望/贡献。配套文档 `Bonstra/c2000doc` 和 `Bonstra/pfe_tools` 对理解 PFE 极有价值。

### 推荐
> **主线走 A（gfiber 4.1）**，以 **B（3.19.3）作为跳板和永久兜底镜像**。
> 把 6.1 当作长期观望项——等 Bonstra 的 blob-less PFE 通了，才有"真·现代内核 + 板载网卡"。

---

## 3. 安全网（动手前必须就位，否则变砖）

1. **串口控制台**：cmdline 已是 `console=ttyS0,115200n8`。打开机壳找内部 UART 排针（3.3V TTL），接 USB-TTL。**这是唯一能在内核挂掉时中断 u-boot 手动恢复的手段，强烈建议先搞定再刷任何内核。**
2. **A/B 双槽利用**：sda5 是当前在用的 known-good 内核。**新内核只刷到备用槽 sda6**，先确认 u-boot 的 A/B 选择/失败计数逻辑（读 sda7/sda8 脚本 + `panic=3` 行为），让坏内核能自动回退到 sda5。
3. **完整备份**（拉到工作机）：
   ```
   ssh root@<mycloud> 'dd if=/dev/sda5 bs=1M' > kernel1_sda5.img   # 当前内核
   ssh root@<mycloud> 'dd if=/dev/sda6 bs=1M' > kernel2_sda6.img
   ssh root@<mycloud> 'dd if=/dev/sda7 bs=512 count=2048' > boot_sda7.img
   ssh root@<mycloud> 'dd if=/dev/sda8 bs=512 count=4096' > boot_sda8.img
   # 同时备份 /lib/modules/3.2.68 和 /lib/firmware/*c2000.elf
   ```
4. **保留 `pfe_nas_2_00_3` 固件三件套**（class/tmu/util_c2000.elf）——若新驱动需要旧固件，这是唯一来源。

---

## 3.5 备份资源 + 已复原的编译/刷写流程（2026-06-15 落地）

整个 fox-exe.ru `Developing/` 目录（438M，19 个文件，gzip 校验全 OK）已镜像到
**builder `~/wd-mycloud-kernel/dl/fox-exe/`**。要点：

- `src_linux-3.2.68-wd.tgz`(163M) = **自包含完整源码树**：`linux/`(内核) + `kmodules/mspd-c2k/`(**PFE 驱动**) + `kmodules/iscsitarget-code/`。与 mycloud /data 上那份同源 → **不依赖被封的 mycloud 也能编译**。
- 另有 3.2.26 / 3.2.40 源码 + 版本间 diff（理解 WD 改动）、`linux-kernel-3.2.68.conf`(配置)、`-64k` 变体、各版本 `*-bin.tar.gz`(预编译内核)、`MiniOS.tar.gz`(51M, buildroot 恢复系统/跑 3.2.68) + `recovery-ramdisk.tgz`(恢复 ramdisk)。

### ✅ 工具链简化：用现代 `arm-linux-gnueabihf-`，不必复活 2014 老链
Howto 官方流程就是用现代 hardfloat 工具链 + 一个小补丁编 WD 3.2.68：
```
apt-get install build-essential u-boot-tools libncurses-dev qemu-user-static debootstrap gcc-arm-linux-gnueabihf
# 先打 GCC 兼容补丁（否则新 gcc 编不过）：
#   kernel - new gcc fix.patch  →  改 2 处：
#   - arch/arm/kernel/return_address.c：注释掉 return_address() 桩函数 + #warning
#   - arch/arm/include/asm/ftrace.h：extern inline → static inline（GCC5+ inline 语义变更）
make TOOLCHAIN_DIR=<toolchain根> CROSS_COMPILE=arm-linux-gnueabihf- config
make TOOLCHAIN_DIR=<toolchain根> CROSS_COMPILE=arm-linux-gnueabihf- all   # 产物 _bin/uImage + _bin/lib/*
```

### 刷写（Howto 原文，注意分区号）
```
dd if=_bin/uImage of=/dev/sda5      # 主内核分区（设备本机视角；Howto 在外接机上是 sdb5）
```
> ⚠️ 安全做法仍是**先刷 sda6 + 改 barebox 配置指向 6 测试**，确认稳定再覆盖 sda5；因 P6「Not used」不会自动回退，**串口控制台是刚需**。

### PFE 网卡上线的关键配置（社区"网卡起不来"坑的精确解）
```
/etc/modules:        pfe lro_mode=1 tx_qos=1 alloc_on_init=1 disable_wifi_offload=1
/lib/modules/<ver>/modules.symbols:  alias symbol:comcerto_fpp_send_command pfe
                                     alias symbol:comcerto_fpp_register_event_cb pfe
/lib/modules/<ver>/modules.dep:      kernel/pfe.ko:
# 然后 depmod 校验
```

### 恢复/兜底
- `MiniOS.tar.gz` 解到根分区 + 从 `Linux-3.2.68-bin.tar.gz` 刷内核到 P5 即可起一个最小可用系统。
- 配合 `recovery-ramdisk.tgz`。

---

## 4. 分阶段执行计划

### Phase 0 — 闭环验证（用现有 3.2.68 源码）

> ✅ **构建环境地基已找回**（2026-06-15 核实）：2021 那台虚机虽然没了，但整套 WD 官方构建系统**完整保存在 mycloud 的 `/data/workspace/` 上**（在 2.7T 数据盘，没随虚机消失）：
> - **源码** `/data/workspace/linux-3.2.68-wd/`：`linux/`（含 `arch/arm/configs/sequoia_defconfig`）+ `kmodules/mspd-c2k/pfe`（PFE 驱动）+ `kmodules/iscsitarget-code` + WD 官方 `Makefile`（默认目标 `sequoia`）+ `myconfig` + 干净源码包 `src_linux-3.2.68-wd.tgz`(163M)
> - **工具链** `/data/workspace/firmware/packages/toolchain/arm-cortex_a9-linux-gnueabi-4.7.2.60.tgz`(47M)：**预编译二进制**（crosstool-NG，GCC 4.7.2，正是编出在跑内核的那个），解压即用
> - **2021 构建产物** `/data/workspace/new_kernel_3.2.68/`：uImage + modules + firmware（可做对照）
> - 旧 uImage 备份 `/data/workspace/uImageOld`(99M)
>
> **新构建主机选定为 builder 主机**（Ubuntu 24，x86_64，136G 空闲，有 32-bit 加载器可跑 2014 工具链，make/gcc/g++/bc/bison/flex/mkimage 齐全，仅缺 menuconfig 用的 libncurses5-dev）。工作区已建 `~/wd-mycloud-kernel/`。
> **网络拓扑**：builder 与 mycloud 不在同一网（builder 到 mycloud `No route to host`），传输需经工作机中转：`ssh mycloud cat FILE | ssh builder 'cat > FILE'`。
> **构建命令**（在 builder 上）：解压工具链 → `make TOOLCHAIN_DIR=<toolchain根> CROSS_COMPILE=arm-cortex_a9-linux-gnueabi- sequoia` → 产物在 `_bin/`（uImage + lib/modules + pfe.ko + *.elf 固件）。
>
> ⚠️ **运维注意**：mycloud 上有 **fail2ban**——短时间大量 SSH 连接会被自动封禁(约10分钟，表现为端口 timeout 但 ICMP 仍通)。后续操作应复用单条 SSH 连接（ControlMaster），避免高频新建连接。

先**不换版本**，纯粹打通"改 .config → 交叉编译 → mkimage → dd 写 sda6 → 重启 → 验证"的完整回路，并验证从 sda6 启动后能正常回退到 sda5。`/proc/config.gz` 已存档（工作机 `/tmp/mycloud-config-3.2.68.gz`），可作为新内核 config 的种子。

### Phase 1 — 工具链升级
- 4.1 用 Linaro 4.7 偏老。换现代 `arm-linux-gnueabihf-`（GCC 7–10，对应社区 3.19→4.1 经验里的 7.2.1）。
- 保持 hardfloat + ARMv7-A + NEON，匹配 Debian armhf 用户态。

### Phase 2 — 移植 gfiber 4.1 到 sequoia 板
1. clone `kernel/mindspeed` 的 `newkernel-4.1`。
2. 对比 `arch/arm/mach-comcerto/` 下 GFRG200 与 WD sequoia 的差异：
   - 内存大小（GFRG200 可能 ≠ 256MB）、内存映射、`zone_dma`（dmesg 显示 `zone_dma size=2c00000`）。
   - uImage load/entry **必须 0x0f008000**。
   - 分区/启动：沿用 sda5/6/7/8 现有约定。
3. 以 `/proc/config.gz` 为基准合并 defconfig，关掉用不到的大件（省内存）。

### Phase 3 — PFE 驱动 + 固件对齐（成败关键）
- 优先用 **gfiber 4.1 自带的 pfe 驱动 + 其配套固件**（驱动↔固件强耦合，混用极易失败）。
- 若 gfiber 固件在 WD 板上行为异常，再试回退到你现有的 `pfe_nas_2_00_3` 固件，逐项对比寄存器/EMAC 配置（参考 `Bonstra/c2000doc` 理解 BMU/EMAC/HIF）。
- 注意社区那个坑：**用完整 `modprobe`（非 busybox）确保 pfe 模块参数被正确传入**，否则网卡起不来。

### Phase 4 — 刷写 + 验证（只动 sda6）
```
mkimage -A arm -O linux -T kernel -C none \
        -a 0x0f008000 -e 0x0f008000 -n "Linux-4.1.x" \
        -d zImage uImage
# 写备用槽，保留 sda5 known-good
dd if=uImage of=/dev/sda6 bs=1M
# 同步新内核 modules 到 /lib/modules/4.1.x（注意别覆盖 3.2.68 那套）
```
逐项验收：串口 boot log → SMP 双核 → SATA/RAID(md1) → **PFE 网卡 ping/iperf** → USB → RTC → 在新内核上 Debian 用户态完整起来（systemd / docker）。
> 失败就靠 u-boot 回退 sda5；彻底搞定并稳定运行数天后，再把 sda5 也更新为新内核。

### Phase 5 — 收尾
- 固化构建脚本（defconfig + 工具链 + mkimage + dd 一键化）。
- 文档化 A/B 槽含义和恢复流程。

---

## 5. 主要风险一览

| 风险 | 等级 | 缓解 |
|---|---|---|
| PFE 驱动/固件在新内核跑不起来 → 无网络 | 🔴 高 | 用 gfiber 配套固件；保留旧固件回退；先验证 3.19.3 |
| 变砖且无串口无法恢复 | 🔴 高 | **先接 UART**；只刷 sda6 留 sda5；全量 dd 备份 |
| GIC/DMA 等跨版本 API 变化 | 🟡 中 | 直接用已移植好的 gfiber 4.1，别自己从 3.2 爬版本 |
| 256MB 内存被新内核吃紧 | 🟡 中 | 精简 defconfig，关无用子系统 |
| 2021 构建主机/源码丢失 | 🟡 中 | Phase 0 先确认地基还在 |
| GFRG200↔sequoia 板级差异 | 🟡 中 | 逐项对比 mach-comcerto，保持 load addr 0x0f008000 |

---

## 6. 参考来源
- [Google Fiber kernel/mindspeed (gfiber.googlesource.com)](https://gfiber.googlesource.com/kernel/mindspeed) — `newkernel-4.1` / `newkernel_dev` 分支，**GFRG200 内核 4.1 源码**
- [WD Community: [Devel] Gen1 possible kernel bump to 3.19](https://community.wd.com/t/devel-gen1-possible-kernel-bump-to-3-19/241119) — 同款 sequoia 板 3.2→3.19.3 实战
- [Bonstra/linux-ls1024a](https://github.com/Bonstra/linux-ls1024a) — Linux 6.1 重写移植（PFE 暂缺）
- [Bonstra/c2000doc](https://github.com/Bonstra/c2000doc) — Comcerto 2000 / LS1024A 逆向文档（PFE/BMU/EMAC）
- [Bonstra/pfe_tools](https://github.com/Bonstra/pfe_tools) — PFE 逆向工具
- [TechInfoDepot: Google Fiber Network Box (GFRG200)](https://techinfodepot.shoutwiki.com/wiki/Google_Fiber_Network_Box_(GFRG200)) — 硬件规格
