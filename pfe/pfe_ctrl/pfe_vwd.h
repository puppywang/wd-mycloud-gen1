#ifndef _PFE_VWD_H_
#define _PFE_VWD_H_

/*
 * TODO-6.2-PORT: pfe_vwd.c (WiFi offload / virtual-WiFi-device) is DROPPED
 * from the build on this device (WiFi offload disabled). This header is kept
 * as a minimal stub so that:
 *   - struct pfe keeps its "struct pfe_vwd_priv_s vwd" member (layout/ABI),
 *   - pfe_mod.c still links against pfe_vwd_init()/pfe_vwd_exit().
 * The full implementation lives in ../dropped/pfe_vwd.c if ever needed.
 */

#include <linux/cdev.h>
#include <linux/interrupt.h>
#include <linux/netdevice.h>

#define MAX_VAP_SUPPORT 2
#define VWD_TXQ_CNT	16
#define VWD_RXQ_CNT	2

struct vap_desc_s {
	struct net_device *dev;
	unsigned int   ifindex;
	unsigned char  ifname[12];
	unsigned char  macaddr[6];
	unsigned short vapid;
	unsigned short programmed;
	unsigned short bridged;
};

struct pfe_vwd_priv_s {
	struct pfe		*pfe;
	unsigned char name[12];
	struct cdev char_dev;
	int char_devno;
	struct vap_desc_s vaps[MAX_VAP_SUPPORT];
	int vap_count;
	int vap_programmed_count;
	int vap_bridged_count;
	spinlock_t vaplock;
	spinlock_t vwd_tx_lock[VWD_TXQ_CNT];
	struct hif_client_s client;
	struct net_device	dummy_dev;
	struct napi_struct	low_napi;
	struct napi_struct	high_napi;
	int fast_path_enable;
	int fast_bridging_enable;
	int fast_routing_enable;
	u32 pkts_transmitted;
	u32 pkts_slow_forwarded[VWD_RXQ_CNT];
	u32 pkts_tx_dropped;
	u32 pkts_rx_fast_forwarded[VWD_RXQ_CNT];
	u32 rx_skb_alloc_fail;
	u32 msg_enable;
};

/* TODO-6.2-PORT: no-op stubs (WiFi offload disabled on this device). */
static inline int pfe_vwd_init(struct pfe *pfe) { return 0; }
static inline void pfe_vwd_exit(struct pfe *pfe) { }

#endif /* _PFE_VWD_H_ */
