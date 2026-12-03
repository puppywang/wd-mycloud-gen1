#ifndef _PFE_COMPAT_RESET_H_
#define _PFE_COMPAT_RESET_H_
/*
 * TODO-6.2-PORT: shim replacing the comcerto board header <mach/reset.h>
 * (gone in 6.2). The IPSec/SPACC blocks were reset via c2000_block_reset()
 * and by poking CLKCORE_BLK_RESET bits directly. On 6.2/LS1024A these are the
 * reset controller (compatible "fsl,ls1024a-reset") lines:
 *     COMPONENT_AXI_IPSEC_EAPE  -> LS1024A_AXI_IPSEC_EAPE_RST  (0x02a1)
 *     COMPONENT_AXI_IPSEC_SPACC -> LS1024A_AXI_IPSEC_SPACC_RST (0x02a2)
 *     IPSEC_RST_N / PRNG_RST_N  -> LS1024A_IPSEC_EAPE_CORE_RST (0x08c0) etc.
 * They must be driven via devm_reset_control_get()/reset_control_assert().
 * The stubs below are NO-OPS so the control-plane links; they DO NOT actually
 * reset the hardware -> IPSec offload will not function until wired to DT.
 */

enum {
	COMPONENT_AXI_IPSEC_EAPE,
	COMPONENT_AXI_IPSEC_SPACC,
};

/* TODO-6.2-PORT: no-op. Replace with reset_control_assert/deassert(). */
static inline void c2000_block_reset(int block, int state) { (void)block; (void)state; }

/* TODO-6.2-PORT: these used to be a mapped CLKCORE register + bit masks.
 * Point CLKCORE_BLK_RESET at a dummy so the |= compiles; real port must use
 * the reset framework, not a raw register write. */
extern u32 pfe_compat_dummy_blk_reset;
#define CLKCORE_BLK_RESET	(&pfe_compat_dummy_blk_reset)
#define IPSEC_RST_N		(1u << 0)
#define PRNG_RST_N		(1u << 1)

#endif /* _PFE_COMPAT_RESET_H_ */
