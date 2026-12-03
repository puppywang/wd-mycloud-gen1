# Comcerto-2000 / LS1024A PFE driver — 3.2 -> 6.2 PORT notes

> **Status (2026-12):** working. This exact source tree builds the `pfe.ko` that is
> deployed on the My Cloud (`/lib/modules/6.2.0-gd751daba2d85-dirty/extra/pfe.ko`,
> sha256 `b9036c6d…`), bringing up `eth5` at 1 Gbps/Full; the box has run on it
> for weeks. The notes below were written at the scaffold stage. The platform
> TODOs still apply: the DDR carve-out is still hard-coded to 0x03400000/12 MiB,
> which matches the `pfe@3400000` reserved-memory node in
> `kernel/patches/0001-*.patch`. The DT node now lives in that patch, not in
> `pfe.dts.stub`. In this repository the driver is built by `scripts/build-pfe.sh`.

Working tree: ~/wd-mycloud-kernel/pfe-port (copy of src/kmodules/mspd-c2k/pfe)
Kernel: ~/wd-mycloud-kernel/bonstra-pfe (Bonstra linux-ls1024a, v6.2.0), ARCH=arm,
        CROSS_COMPILE=arm-linux-gnueabihf- (GCC 13.3), multi_v7_defconfig +ARCH_LS1024A,
        modules_prepare only.
Build:  make -C ~/wd-mycloud-kernel/bonstra-pfe \
             M=~/wd-mycloud-kernel/pfe-port/pfe_ctrl modules ARCH=arm \
             CROSS_COMPILE=arm-linux-gnueabihf-

## RESULT
ALL ~50 objects compile; pfe.o links; MODPOST runs; **pfe.ko (267 KB ARM EABI5,
vermagic 6.2.0 ARMv7) is produced.** The only modpost "undefined" warnings (10
distinct: strcpy, skb_put, free_irq, release_firmware, dma_pool_create,
alloc_etherdev_mqs, mdiobus_alloc_size, is_vmalloc_addr, param_ops_uint,
outer_cache) are ALL standard kernel exports and appear only because a
modules_prepare-only tree has no Module.symvers. Cross-checked against a
fully-built kernel symvers: 0 genuinely-missing symbols.

This is a SCAFFOLD: it compiles+links, but does NOT yet bind/run correctly
because platform integration (DT clocks/resets/reg/reserved-mem actually
populating struct pfe + per-GEMAC PHY config) is intentionally left as TODO.

## SCAFFOLD STRUCTURE
Kept in build (pfe.ko), kernel glue: pfe_mod pfe_hw pfe_firmware pfe_ctrl
  pfe_ctrl_hal pfe_hif pfe_hif_lib pfe_eth pfe_pcap(noop) pfe_sysfs pfe_diags
  pfe_platform  + ~38 control-plane objects from pfe/common + pfe/c2000.
DROPPED (moved to pfe-port/dropped/): pfe_pci.c (PCIe-EVM probe variant),
  pfe_vwd.c (+pfe_vwd.h replaced by stub; WiFi offload), pfe_emulation.c,
  pfe_unit_test.c.
New files:
  pfe_ctrl/Kbuild              - out-of-tree module makefile (replaces recursive 3.2 Makefile)
  pfe_ctrl/pfe_vwd.h           - stub: keeps struct pfe_vwd_priv_s + no-op init/exit
  pfe_ctrl/pfe_compat_reset.h  - stub for <mach/reset.h> (c2000_block_reset/CLKCORE_BLK_RESET)
  pfe_ctrl/pfe_platform.c      - REWRITTEN probe: DT/devm/reset framework (was board-file)
  pfe.dts.stub                 - device-tree pfe@9c000000 node stub

## MECHANICAL API FIXES APPLIED (symbol -> fix)
pfe_eth.c (14):
  - ethtool get_settings/set_settings -> get_link_ksettings/set_link_ksettings;
    phy_ethtool_gset/sset -> phy_ethtool_ksettings_get/set
  - .get_settings/.set_settings members -> .get_link_ksettings/.set_link_ksettings
  - netif_napi_add(dev,n,poll,WEIGHT) x3 -> netif_napi_add_weight(...) (weight preserved)
  - napi_complete(n) -> napi_complete_done(n, work_done)
  - init_timer + .data/.function -> timer_setup(); callback (unsigned long)->(struct timer_list*) + from_timer()
  - net_device.trans_start = jiffies -> netif_trans_update(dev)
  - net_device.last_rx = jiffies -> removed (core tracks it)
  - skb_add_rx_frag(...) x2 -> +truesize arg (5->6 args)
  - ndo_select_queue (+struct net_device *sb_dev arg)
  - ndo_set_features (u32 -> netdev_features_t)
  - phy_connect (dropped flags arg: 5->4 args)
  - alloc_skb_header(size,data,gfp) [Mindspeed 3.2 skbuff.c patch] -> #define to build_skb(data,size)
  - __memcpy() private helper -> renamed pfe_memcpy (clashed with arch/arm asm/string.h)
pfe_hif.c (3): napi_complete->napi_complete_done; netif_napi_add->netif_napi_add_weight;
  IRQF_DISABLED -> 0 (flag removed in 4.1)
pfe_diags.c (3): dropped <mach/{hardware,debug,memory}.h> -> <linux/io.h>+<linux/mm.h>;
  init_timer+.function -> timer_setup; loop callback signature
pfe_hif_lib.c (1): <asm/system.h> (removed 3.4) -> <linux/io.h>
pfe_hif.h (1): __memcpy -> pfe_memcpy
pfe_firmware.c (1): system_rev -> CHIP_REVISION()
pfe_ctrl_hal.c (1): return &msg_buf (char[256]) -> (HostMessage*)&msg_buf  [-Werror=incompatible-pointer-types]
pfe/c2000/pfe/pfe.h (1): CHIP_REVISION() system_rev -> stub return 1 (system_rev global gone on ARM multiplatform)
pfe/common/module_ipv4.h + module_ipv6.h: crc32_be -> pfe_crc32_be (clashed with <linux/crc32.h>)
pfe/common/layer2.h (1): bare "return;" in u8 fn -> return itf_type  [-Werror=return-type]
pfe/common/query_Rx.c (2) + control_stat.c (1): container_of(slist_head*, ...,list[slist_entry])
  -> cast (struct slist_entry*) [modern container_of type-checks; layout-compatible]

Kbuild also demotes (NOT 3.2->6.2 API; GCC4.5-vs-13 C-dialect) to warnings:
  -Wno-error= strict-prototypes, old-style-declaration, return-type,
  incompatible-pointer-types, implicit-function-declaration, int-conversion,
  discarded-qualifiers, unused-variable, unused-function.

## PLATFORM INTEGRATION (scaffolded; the real remaining work) — TODO-6.2-PORT
pfe_platform.c probe rewritten:
  - clk_get(NULL,"axi") -> devm_clk_get(dev,"axi"/"pfe") + clk_prepare_enable
  - raw AXI_RESET_1 (COMCERTO_APB_CLK_BASE+0x54 bit3 = PFE_SYS_AXI_RESET) bit-bang
    -> devm_reset_control_get(dev,"pfe_sys") + reset_control_assert/deassert
    (LS1024A_AXI_PFE_SYS_RST = 0x02a3)
  - .driver.of_match_table = {"fsl,ls1024a-pfe","mindspeed,comcerto-2000-pfe"}
  - reserved-memory: of_reserved_mem_device_init(dev)
  *** STILL STUBBED: ddr_phys_baseaddr/ddr_baseaddr/ddr_size are hardcoded to the
      tsx31 reserved-mem (0x03400000/0xc00000) + memremap, instead of being read
      from the memory-region phandle. Real port must resolve them from DT. ***
control_ipsec.c: <mach/reset.h> -> pfe_compat_reset.h; c2000_block_reset() and
  CLKCORE_BLK_RESET|IPSEC_RST_N are NO-OP stubs (IPSec reset not wired) ->
  map to LS1024A_AXI_IPSEC_EAPE_RST/_SPACC_RST + LS1024A_IPSEC_EAPE_CORE_RST.
pfe_eth.h: comcerto_{eth,mdio,pfe}_platform_data structs + GEMAC_* macros +
  static comcerto_pfe_pdata were board-file-supplied for C2000 (header only
  defined them for PCI/EMUL); now defined unconditionally with a STATIC DEFAULT.
  Real port: per-GEMAC MAC/phy-mode/phy-handle/mdio from DT sub-nodes.
CHIP_REVISION(): hardcoded 1 -> read OTP / device-id reg via DT (apb).

## DT NODE STUB: pfe-port/pfe.dts.stub  (pfe@9c000000)
reg axi/apb/iram/ipsec (from comcerto-2000.h), interrupts GIC_SPI 4 (=IRQ_PFE_HIF
hwid36), clocks axi+pfe via &clkcore, resets pfe_sys via &clkreset,
memory-region -> &pfe_reserved (label the existing ls1024a-tsx31.dts node).
