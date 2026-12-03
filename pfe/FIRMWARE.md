# PFE 固件（不在仓库里）

`pfe.ko` 运行时会从 `/lib/firmware/` 加载三个 PE（Packet Engine）固件。它们是 Mindspeed / WD 的二进制文件，不在 GPL 范围内，所以本仓库不再分发。

| 文件 | sha256 |
|---|---|
| `class_c2000.elf` | `e1253a788d166acdbbafe050dd82b1e56f09bcd214a33945e089a44e39c883fa` |
| `tmu_c2000.elf`   | `63b337a8325122d77e0190022a5d1caf5941eb7fd3c4dcc03c51859b132c97ef` |
| `util_c2000.elf`  | `5fb4ebae7f2592f14065d8413ca9d0a498cbb55cc30e90cd4b1294f2e7790f4d` |

获取方法，任选其一：

- **WD 官方 GPL 源码包** `gpl-source-wd_my_cloud-04.05.00-334.zip`：在 `packages/kernel_3.2/kmodules/mspd-c2k/pfe/pfe/firmware/` 下。
- **原厂 3.2 系统 / 已在运行的设备**：在 `/lib/firmware/` 下。

把三个文件放到 `private/firmware/` 目录（已被 git 忽略），或者用环境变量 `PFE_FW_DIR` 指定目录。之后 `scripts/build-pfe.sh` 会先校验上面的 sha256，再把它们复制到 `out/firmware/`。CI 里没有固件，只编译 `pfe.ko` 本身，所以构建不依赖这些文件。

另外，barebox 自己的 PFE 固件（`barebox/fw/*_elf`）是 WD 发布的 barebox GPL 源码包的一部分，编 uloader 需要用到，所以留在仓库里。
