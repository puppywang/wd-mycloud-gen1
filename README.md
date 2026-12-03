# WD My Cloud Gen1：Linux 6.2 + PFE 板载千兆 + 900 MHz uloader

WD My Cloud Gen1 单盘版（板代号 *sequoia*，SoC 为 Mindspeed Comcerto 2000 / NXP LS1024A，双核 Cortex-A9，256 MiB 内存）。原厂是 3.2 内核，本仓库把它升级到 **Linux 6.2 + Debian 12**，并且**保留了板载千兆网卡（PFE）**。

[![build](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)

## 当前在设备上运行的版本

| 组件 | 版本 / 校验 | 来源 |
|---|---|---|
| 内核 | `6.2.0-gd751daba2d85-dirty`，uImage 名称 `Linux-6.2-wd-pfe`，放在 **sda6** | [Bonstra/linux-ls1024a](https://github.com/Bonstra/linux-ls1024a) @ `d751daba2d85` + [`patches/kernel/`](patches/kernel/) + [`configs/kernel-6.2-wdmycloud.config`](configs/kernel-6.2-wdmycloud.config) |
| 网卡驱动 | `pfe.ko`，sha256 `b9036c6d…`，安装在 `/lib/modules/<krel>/extra/` | [`pfe/`](pfe/)：厂商 3.2 PFE 驱动移植到 6.2，说明见 [`pfe/PORT-NOTES.md`](pfe/PORT-NOTES.md) |
| PFE 固件 | `class/tmu/util_c2000.elf`，安装在 `/lib/firmware/` | 厂商二进制，**不在本仓库**，获取方法和 sha256 见 [`pfe/FIRMWARE.md`](pfe/FIRMWARE.md) |
| 一级引导 | uloader 900 MHz（CLK_CFG5 + EXTPHY 25 MHz），位于 SPI @0x0 | [`barebox/`](barebox/) + [`patches/barebox/`](patches/barebox/)，过程见 [`docs/OVERCLOCK-REVIEW.md`](docs/OVERCLOCK-REVIEW.md) |
| 二级引导 | 原厂 barebox 2011.06（未改动） | [`prebuilt/barebox_2ndstage.bin`](prebuilt/) |
| 启动脚本 | barebox env `/env/bin/boot_sata`：把内核加载到 0x05008000 | [`bootenv/boot_sata`](bootenv/boot_sata)，原因见 [`docs/BOOT-CRC-PFE-DMA.md`](docs/BOOT-CRC-PFE-DMA.md) |
| 用户态 | Debian 12 (bookworm) armhf，根分区通过 PARTUUID 指定 | 不在本仓库 |

设备上 cpufreq 可在 450 / 600 / 900 MHz 之间切换（OPP 表在 `patches/kernel/0002`），`eth5` 能跑到 1 Gbps/Full。

## 仓库结构

```
barebox/          WD GPL barebox-2011.06.0 源码（原样导入后，另有两个修复提交）
patches/barebox/  可选补丁：选择 CLK_CFG5（ARM 900 MHz）
patches/kernel/   基于 Bonstra 6.2 的补丁：板级 DTS（含 PFE 节点和预留内存）、CPU OPP 表
configs/          6.2 内核完整 .config（就是编出现网内核的那份）
pfe/              PFE 树外驱动（6.2 移植版）；PE 固件不在仓库里，见 pfe/FIRMWARE.md
scripts/          构建脚本（本地和 CI 共用）
bootenv/          barebox 启动脚本：现用版本和修复前的版本
prebuilt/         已有的二进制：900 MHz uloader、原厂二级 barebox、旧 3.2 的 m25p80.ko 等
docs/             内核升级方案、超频分析、启动 CRC 故障复盘、3.2 时钟驱动参考
```

Git 历史中，PFE 和 barebox 都是**先原样导入厂商代码，再单独提交改动**，所以 `git log -p pfe/`、`git log -p barebox/` 看到的就是移植和修复的完整 diff。

## 构建

### GitHub Actions

推送到 `main`、提 PR、手动触发 (workflow_dispatch) 都会运行 [`.github/workflows/build.yml`](.github/workflows/build.yml)：

| Job | 产物（Artifacts） |
|---|---|
| `kernel` | `uImage`、`zImage`、`ls1024a-wdmycloud.dtb`、`modules-<krel>.tar.gz`、`pfe.ko`、`kernel.config` |
| `uloader` | `uloader-650.bin`、`uloader-900.bin` |

打 `v*` 形式的 tag（如 `git tag v6.2-wd1 && git push --tags`）时，还会把上述产物和 `SHA256SUMS` 一起发布成 GitHub Release。

内核 job 用 ccache 缓存。第一次全量编译较慢（约 820 个模块）：私有仓库的标准 runner 只有 2 核，可能要一个多小时，之后命中缓存会快很多。只改 `docs/`、`prebuilt/`、`*.md` 不会触发构建。

### 本地构建（Ubuntu 24.04 x86_64）

```bash
sudo apt install gcc-arm-linux-gnueabihf libc6-dev-armhf-cross u-boot-tools bc bison flex libssl-dev libelf-dev kmod cpio ccache
bash scripts/build-kernel.sh      # -> out/uImage, out/modules-*.tar.gz ...
bash scripts/build-pfe.sh         # -> out/pfe.ko（private/firmware/ 里有固件时也会放到 out/firmware/）

# uloader 需要 Linaro GCC 4.7（32 位 x86 程序，脚本会自动下载并校验）
sudo dpkg --add-architecture i386 && sudo apt update
sudo apt install libc6:i386 libstdc++6:i386 zlib1g:i386 openssl
bash scripts/build-uloader.sh 650 900   # -> out/uloader-650.bin, out/uloader-900.bin
```

几点说明：
- **编译器**：内核用 Ubuntu 24.04 自带的 `arm-linux-gnueabihf-gcc` 13.3，和现网内核一致。如果 `olddefconfig` 改动了配置（通常是换了编译器版本），脚本会停下来；设置 `STRICT_CONFIG=0` 可以继续。
- **release 字符串**：补丁用 `git apply` 打上，源码树保持 dirty 状态，所以编出来的 release 仍是 `6.2.0-gd751daba2d85-dirty`，和设备上一致。新编的 `pfe.ko` 或其他模块可以直接用在现有内核上。
- **uImage 大小**：超过 11 MiB（`boot_sata` 读 `0x5800` 扇区）时脚本会报错，见 [`docs/BOOT-CRC-PFE-DMA.md`](docs/BOOT-CRC-PFE-DMA.md)。
- **barebox**：2011 年的代码，现代 GCC 编不过（缺 `compiler-gcc13.h`），所以继续用当年的 Linaro GCC 4.7。镜像头是 `nonlegacy:null`，不签名。

### 构建结果已和现网版本核对（2026-12-03，在 builder 上用本仓库脚本完整构建）

| 产物 | 与设备上 / 当初构建的版本对比 |
|---|---|
| uImage | data size 10,765,933 字节，和 sda6 上 uImage 头记录的一致；zImage 大小一致 |
| `ls1024a-wdmycloud.dtb` | 和当初编出的 dtb **逐字节相同** |
| 内核 `.config` | `olddefconfig` 之后和现网配置完全一致 |
| `pfe.ko` | vermagic 一致：`6.2.0-gd751daba2d85-dirty SMP mod_unload ARMv7 p2v8` |
| `uloader-900.bin` / `uloader-650.bin` | 和当初刷入的 `prebuilt/uloader-900-extphy25.bin`（以及 builder 上的 650 版本）相比，只有镜像头校验和、内嵌的编译时间（`Jun 16 2026 - 23:53:46` 这样的字符串）不同，其余**逐字节相同** |

## 部署（参考步骤；动手前先确认串口可用）

以下操作在 My Cloud 上以 root 执行，产物来自 `out/` 或 Release：

```bash
KREL=6.2.0-gd751daba2d85-dirty
# 先备份当前内核
dd if=/dev/sda6 of=/root/sda6-backup.uImage bs=1M
# 内核：sda6 里存的是裸 uImage
dd if=uImage of=/dev/sda6 bs=1M conv=fsync
# 模块、PFE 驱动、固件
tar -xzf modules-$KREL.tar.gz -C /
install -D -m644 pfe.ko /lib/modules/$KREL/extra/pfe.ko
cp firmware/*_c2000.elf /lib/firmware/   # 设备上已有就不用再拷，见 pfe/FIRMWARE.md
depmod -a $KREL
```

`pfe.ko` 通过 DT modalias（`fsl,ls1024a-pfe`）由 udev 自动加载，`/etc/modules` 里不需要写。

**刷 SPI（uloader）风险很高**：刷坏了只能用串口或 CH341A 救砖。动手前务必先读出整片 SPI 自己备份一份。备份里有设备序列号和原厂 MAC，**不要提交进仓库**；本地放在被 git 忽略的 `private/` 目录里。具体流程和注意事项见 [`prebuilt/README.md`](prebuilt/README.md) 和 [`docs/OVERCLOCK-REVIEW.md`](docs/OVERCLOCK-REVIEW.md)。

## 已知限制 / TODO

- PFE 驱动里 DDR 预留区地址仍写死为 0x03400000 / 12 MiB，和 DTS 中的 `pfe@3400000` 对应，还没改成从 DT 读取。详见 `pfe/PORT-NOTES.md`。
- 6.2 内核下 SPI NOR 还没有出现 `/dev/mtd*`，目前没法在 Linux 里在线刷 SPI。
- `eth5` 现在用的不是原厂 MAC（原厂 MAC 存在 barebox env 的 `eth0.ethaddr` 里）。需要固定 DHCP 地址时，可以在 `/etc/network/interfaces.d/eth5` 里加 `hwaddress ether …`。
- 板级 DTS 是从 QNAP TS-x31 的 DTS 改来的，SATA 的 `ports-implemented = <3>` 还没收紧到实际使用的端口。

## 上游与参考

- 内核基线：[Bonstra/linux-ls1024a](https://github.com/Bonstra/linux-ls1024a)（分支 `ls1024a`），Bonstra 的文档见 [c2000doc](https://github.com/Bonstra/c2000doc)，工具见 [pfe_tools](https://github.com/Bonstra/pfe_tools)
- WD 官方 GPL 源码包 `gpl-source-wd_my_cloud-04.05.00-334`：barebox 和 mspd-c2k PFE 驱动都取自这里
- Linaro GCC 4.7-2013.01：<https://launchpad.net/linaro-toolchain-binaries/trunk/2013.01>
- 更早的方案和分析：[`docs/KERNEL-BUMP-PLAN.md`](docs/KERNEL-BUMP-PLAN.md)、[`docs/OVERCLOCK-REVIEW.md`](docs/OVERCLOCK-REVIEW.md)

## 许可

`barebox/`、`pfe/` 的源码和内核补丁按各自上游采用 GPL-2.0。PFE 的 PE 固件二进制不在 GPL 范围内，所以没有放进本仓库（见 `pfe/FIRMWARE.md`）。`barebox/fw/` 下的 PFE 固件是 WD 发布的 barebox GPL 源码包原有的内容，编 uloader 需要，所以保留。
