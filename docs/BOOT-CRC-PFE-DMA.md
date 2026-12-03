# 6.2 内核启动报 `Bad Data CRC`：barebox PFE 收包 DMA 覆盖内核镜像

> 2026-10-17 定位并修复。修复后的启动脚本是 [`bootenv/boot_sata`](../bootenv/boot_sata)，修复前的原版保存在 [`bootenv/boot_sata.before-2026-10-17`](../bootenv/boot_sata.before-2026-10-17)。

## 现象

开机时偶发（时有时无）：

```
Success: 22528 sectors read into address 03008000 from sector 0x056ec800
   Verifying Checksum ... Bad Data CRC
```

当时已经确认 sda6 上的 uImage 是好的。

## 定位

1. **读盘没有漏写**：先把缓冲区填满 0xaa 再 `satapart`，11 MiB 全部被覆盖，末尾就是追加的 DTB。
2. **参考数据正确**：在 builder 上用 `zImage + ls1024a-wdmycloud.dtb` 重新拼出数据，CRC 为 0x692e4752，和 uImage 头里一致。
3. **二分比 CRC**：先按 1 MiB、再按 64 KiB 分块，和内存里的数据比对。只有 `0x03884880` 附近约 2.3 KB 不一致。
4. **导出那段内存**：内容是以太网帧，`ff:ff:ff:ff:ff:ff ← <局域网某主机 MAC>`，类型 0x0806（ARP 广播）。

## 根因

- barebox 的 PFE 驱动把 DDR 缓冲区固定在 **0x03800000**（`drivers/net/comcerto/c2000_eth.h` 中的 `CONFIG_DDR_PHYS_BASEADDR`）。`/env/bin/init` 执行 `rxicmp` 之后，局域网上的广播包会持续 DMA 到这里。
- 原来的 `boot_sata` 把内核读到 **0x03008000**，`init` 里也只定义了 `3M@0x3008000(uImage)`。
- 3.2 内核约 3 MB，碰不到 0x03800000。6.2 内核 + DTB 约 10.3 MB，占用 0x03008000–0x03A4C6AD，正好覆盖这块缓冲区。读盘到校验之间只要收到一个广播包，CRC 就会失败。是否出错取决于这个时间窗口里有没有广播包，所以表现为时有时无。

## 修复（已写入 SPI env0 并 `saveenv`）

```
delpart /dev/mem.uImage
addpart /dev/mem 12M@0x5008000(uImage)
satapart 0x5008000 6 0x5800; bootm /dev/mem.uImage
```

修复后验证过冷启动自动引导：`Verifying Checksum ... OK`，接着 `Linux-6.2-wd-pfe` 启动，`eth5: Link is Up - 1Gbps/Full`。

Linux 这边不需要改：DTS 已经把 `0x03400000 + 12 MiB` 设为 `no-map`，留给 PFE 使用。

## 约束（改内核/启动脚本时注意）

- barebox 的任何加载缓冲区都要**避开 0x03400000–0x04000000**。
- `0x5800` 扇区就是 11 MiB 上限。`scripts/build-kernel.sh` 会检查 uImage 大小，超过 `UIMAGE_MAX_BYTES` 时直接报错。内核涨过这个大小时，要同时调大扇区数和 `12M` 窗口。

## 在 barebox 里修改 env 的方法

参考步骤，需要串口（内部 3.3 V TTL UART，115200 8N1）。

1. 开机时按任意键停在 `Barebox-C2K >/`。
2. 用 `edit /env/bin/boot_sata` 修改，或者用 `echo` 逐行写入。
3. 写完用 `cat` 回读确认，然后 `saveenv`。
4. `reset`，完整走一遍自动引导，确认能正常启动。
