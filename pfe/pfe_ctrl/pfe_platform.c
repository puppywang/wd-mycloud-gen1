/*
 * pfe_platform.c - PFE platform_driver glue.
 *
 * 3.2 -> 6.2 PORT (see TODO-6.2-PORT markers):
 *   - clk_get(NULL,"axi")            -> devm_clk_get(dev, "axi"/"pfe")
 *   - raw AXI_RESET_1 register write  -> reset_control_assert/deassert()
 *     (was a comcerto board-file register; now LS1024A reset framework via DT,
 *      reset id LS1024A_AXI_PFE_SYS_RST)
 *   - reserved-memory (PFE DDR carve-out) bound via of_reserved_mem_device_init()
 *   - .driver.of_match_table added so the driver binds to a "fsl,ls1024a-pfe"
 *     device-tree node instead of a board-file platform_device.
 *
 * The register regions / IRQ are read by *name* from the DT node:
 *   reg-names = "axi","apb","iram","ipsec"   (the "ddr" region now comes from
 *               the reserved-memory phandle, see of_reserved_mem_device_init)
 *   interrupt / interrupt-names = "hif"
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/clk.h>
#include <linux/reset.h>		/* TODO-6.2-PORT: reset framework */
#include <linux/of.h>			/* TODO-6.2-PORT: DT */
#include <linux/of_address.h>
#include <linux/of_reserved_mem.h>	/* TODO-6.2-PORT: reserved-memory */
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/io.h>

#include "pfe_mod.h"

/**
 * pfe_platform_probe -
 */
static int pfe_platform_probe(struct platform_device *pdev)
{
	struct resource *r;
	int rc;
	struct clk *clk_axi;
	struct clk *clk_pfe;
	struct reset_control *rst_pfe_sys;

	printk(KERN_INFO "%s\n", __func__);

	pfe = kzalloc(sizeof(struct pfe), GFP_KERNEL);
	if (!pfe) {
		rc = -ENOMEM;
		goto err_alloc;
	}

	platform_set_drvdata(pdev, pfe);

	/* TODO-6.2-PORT: the PFE DDR carve-out used to be a named "ddr" MEM
	 * resource injected by the comcerto board file. In 6.2 it is the
	 * reserved-memory region (ls1024a-tsx31.dts: pfe@0x03800000,
	 * reg = <0x03400000 0xc00000>). Bind it to this device so that
	 * dma_alloc_coherent()/the firmware loader allocate from it.
	 *
	 * NOTE: of_reserved_mem_device_init() wires the region as the device's
	 * DMA pool but does NOT by itself populate pfe->ddr_phys_baseaddr /
	 * ddr_baseaddr / ddr_size the way the old named resource did. Those
	 * three fields must still be filled (e.g. via of_reserved_mem lookup /
	 * of_address_to_resource on the memory-region phandle, or a small
	 * reserved_mem accessor). Left as the main platform TODO. */
	rc = of_reserved_mem_device_init(&pdev->dev);
	if (rc && rc != -ENODEV && rc != -EINVAL) {
		printk(KERN_INFO "of_reserved_mem_device_init() failed: %d\n", rc);
		goto err_ddr;
	}
	/* TODO-6.2-PORT: populate ddr_phys_baseaddr/ddr_baseaddr/ddr_size from
	 * the reserved-memory node. Stubbed to keep the probe flow intact. */
	pfe->ddr_phys_baseaddr = 0x03400000;	/* from ls1024a-tsx31.dts */
	pfe->ddr_size = 0xc00000;		/* 12 MiB */
	pfe->ddr_baseaddr = ioremap(pfe->ddr_phys_baseaddr, pfe->ddr_size) /* 6.2-PORT: non-cached for PE/DDR coherency */;
	if (!pfe->ddr_baseaddr) {
		printk(KERN_INFO "memremap() ddr failed\n");
		rc = -ENOMEM;
		goto err_ddr;
	}

	r = platform_get_resource_byname(pdev, IORESOURCE_MEM, "axi");
	if (!r) {
		printk(KERN_INFO "platform_get_resource_byname(axi) failed\n");
		rc = -ENXIO;
		goto err_axi;
	}

	pfe->cbus_baseaddr = ioremap(r->start, resource_size(r));
	if (!pfe->cbus_baseaddr) {
		printk(KERN_INFO "ioremap() axi failed\n");
		rc = -ENOMEM;
		goto err_axi;
	}

	r = platform_get_resource_byname(pdev, IORESOURCE_MEM, "apb");
	if (!r) {
		printk(KERN_INFO "platform_get_resource_byname(apb) failed\n");
		rc = -ENXIO;
		goto err_apb;
	}

	pfe->apb_baseaddr = ioremap(r->start, resource_size(r));
	if (!pfe->apb_baseaddr) {
		printk(KERN_INFO "ioremap() apb failed\n");
		rc = -ENOMEM;
		goto err_apb;
	}

	r = platform_get_resource_byname(pdev, IORESOURCE_MEM, "iram");
	if (!r) {
		printk(KERN_INFO "platform_get_resource_byname(iram) failed\n");
		rc = -ENXIO;
		goto err_iram;
	}

	pfe->iram_phys_baseaddr = r->start;
	pfe->iram_baseaddr = ioremap(r->start, resource_size(r));
	if (!pfe->iram_baseaddr) {
		printk(KERN_INFO "ioremap() iram failed\n");
		rc = -ENOMEM;
		goto err_iram;
	}

	r = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ipsec");
	if (!r) {
		printk(KERN_INFO "platform_get_resource_byname(ipsec) failed\n");
		rc = -ENXIO;
		goto err_ipsec;
	}

	pfe->ipsec_phys_baseaddr = r->start;
	/* Just map only initial 1MB, as it is enough to access espah engine */
	pfe->ipsec_baseaddr = ioremap(r->start, 1 * 1024 * 1024);
	if (!pfe->ipsec_baseaddr) {
		printk(KERN_INFO "ioremap() ipsec failed\n");
		rc = -ENOMEM;
		goto err_ipsec;
	}

	printk(KERN_INFO "ipsec: baseaddr :%x --- %p\n",
	       (u32)pfe->ipsec_phys_baseaddr, pfe->ipsec_baseaddr);

	pfe->hif_irq = platform_get_irq_byname(pdev, "hif");
	if (pfe->hif_irq < 0) {
		printk(KERN_INFO "platform_get_irq_byname(hif) failed\n");
		rc = pfe->hif_irq;
		goto err_hif_irq;
	}

	pfe->dev = &pdev->dev;

	/* TODO-6.2-PORT: the old code bit-banged the comcerto AXI_RESET_1
	 * register (COMCERTO_APB_CLK_BASE + 0x054, bit 3 = PFE_SYS_AXI_RESET).
	 * In 6.2 this is the LS1024A reset controller. Pulse the PFE_SYS AXI
	 * reset via the reset framework instead.
	 *
	 *   old: writel(readl(AXI_RESET_1) |  (1<<3), AXI_RESET_1);
	 *        mdelay(1);
	 *        writel(readl(AXI_RESET_1) & ~(1<<3), AXI_RESET_1);
	 */
	rst_pfe_sys = devm_reset_control_get(&pdev->dev, "pfe_sys");
	if (IS_ERR(rst_pfe_sys)) {
		printk(KERN_INFO "devm_reset_control_get(pfe_sys) failed\n");
		rc = PTR_ERR(rst_pfe_sys);
		goto err_clk;
	}
	reset_control_assert(rst_pfe_sys);
	mdelay(1);
	reset_control_deassert(rst_pfe_sys);

	/* Get the system clock.
	 * TODO-6.2-PORT: old code did clk_get(NULL,"axi") (global clkdev lookup).
	 * With DT, request the per-device clocks by con-id from the node's
	 * clocks/clock-names. "axi" = fabric clock (LS1024A_CLK_AXI);
	 * a "pfe" gate (LS1024A_CLK_PFE/PFE_SYS) should also be enabled. */
	clk_axi = devm_clk_get(&pdev->dev, "axi");
	if (IS_ERR(clk_axi)) {
		printk(KERN_INFO "devm_clk_get(axi) call failed\n");
		rc = PTR_ERR(clk_axi);
		goto err_clk;
	}

	clk_pfe = devm_clk_get(&pdev->dev, "pfe");
	if (IS_ERR(clk_pfe)) {
		printk(KERN_INFO "devm_clk_get(pfe) call failed\n");
		rc = PTR_ERR(clk_pfe);
		goto err_clk;
	}
	/* TODO-6.2-PORT: enable the PFE gate clock (old board file left it on). */
	clk_prepare_enable(clk_axi);
	clk_prepare_enable(clk_pfe);

	pfe->ctrl.clk_axi = clk_axi;
	pfe->ctrl.sys_clk = clk_get_rate(clk_axi) / 1000;  /* save sys_clk value as KHz */

	/* 6.2-PORT FIX: enable PFE AXI-side clock gate (CLK_PFE_SYS = AXI_CLK_CNTRL1
	 * bit3) and clear HFE_RESET, mirroring barebox. The clk/reset frameworks set
	 * up "axi"/"pfe" + AXI_PFE_SYS reset but NOT this AXI gate; clk_disable_unused()
	 * turns it off at boot -> cbus access in pfe_hw_init() stalls the bus (hard hang). */
	{
		void __iomem *clkb = ioremap(0x904B0000, 0x200);
		if (clkb) {
			u32 v = readl(clkb + 0x44); u32 hfe = readl(clkb + 0x100); u32 hdiv = readl(clkb + 0x104); u32 hrst = readl(clkb + 0x108);
			writel(v | (1u << 3), clkb + 0x44);
			writel(hfe | 1u, clkb + 0x100); (void)readl(clkb + 0x100); writel(hrst & ~1u, clkb + 0x108); /* NOPULSE: deassert PFE_CORE_RST only, mirror barebox (no re-pulse of running PEs) */
			writel(readl(clkb + 0x130) | 1u, clkb + 0x130); { writel(readl(clkb+0xc0)|1u,clkb+0xc0); writel(readl(clkb+0xd0)|1u,clkb+0xd0); writel(readl(clkb+0xe0)|1u,clkb+0xe0); } /* EXTPHY0/1/2 ref clk re-enable (clk_disable_unused gated them); GEMTX above */
			(void)readl(clkb + 0x44);
			iounmap(clkb);
		}
	}
	rc = pfe_probe(pfe);
	if (rc < 0)
		goto err_probe;

	return 0;

err_probe:
err_clk:
err_hif_irq:
	iounmap(pfe->ipsec_baseaddr);
err_ipsec:
	iounmap(pfe->iram_baseaddr);
err_iram:
	iounmap(pfe->apb_baseaddr);
err_apb:
	iounmap(pfe->cbus_baseaddr);
err_axi:
	if (pfe->ddr_baseaddr)
		iounmap(pfe->ddr_baseaddr);
err_ddr:
	platform_set_drvdata(pdev, NULL);
	kfree(pfe);
err_alloc:
	return rc;
}

/**
 * pfe_platform_remove -
 */
static int pfe_platform_remove(struct platform_device *pdev)
{
	struct pfe *pfe = platform_get_drvdata(pdev);
	int rc;

	printk(KERN_INFO "%s\n", __func__);

	rc = pfe_remove(pfe);

	/* TODO-6.2-PORT: assert PFE_SYS AXI reset on the way out (was a raw
	 * AXI_RESET_1 register write). devm_reset_control is auto-released. */

	iounmap(pfe->ipsec_baseaddr);
	iounmap(pfe->iram_baseaddr);
	iounmap(pfe->apb_baseaddr);
	iounmap(pfe->cbus_baseaddr);
	if (pfe->ddr_baseaddr)
		iounmap(pfe->ddr_baseaddr);

	platform_set_drvdata(pdev, NULL);

	kfree(pfe);

	return rc;
}

/* TODO-6.2-PORT: bind to a device-tree node instead of a board-file
 * platform_device. See the pfe@... node stub documented in port-notes. */
static const struct of_device_id pfe_match[] = {
	{ .compatible = "fsl,ls1024a-pfe", },
	{ .compatible = "mindspeed,comcerto-2000-pfe", },
	{ },
};
MODULE_DEVICE_TABLE(of, pfe_match);

static struct platform_driver pfe_platform_driver = {
	.probe = pfe_platform_probe,
	.remove = pfe_platform_remove,
	.driver = {
		.name = "pfe",
		.of_match_table = pfe_match,	/* TODO-6.2-PORT */
	},
};

static int __init pfe_module_init(void)
{
	printk(KERN_INFO "%s\n", __func__);

	return platform_driver_register(&pfe_platform_driver);
}

static void __exit pfe_module_exit(void)
{
	platform_driver_unregister(&pfe_platform_driver);
}

MODULE_LICENSE("GPL");
module_init(pfe_module_init);
module_exit(pfe_module_exit);
