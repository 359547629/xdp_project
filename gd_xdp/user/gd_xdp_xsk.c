/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_xsk.h"
#include "gd_xdp_user.h"
#include "../kern/gd_xdp_kern_user_def.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_if.h"

void 
xdp_xsk_destroy(struct xsk_socket_info *xsi)
{
    if (!xsi)
        return;

    if (xsi->xsk)
        xsk_socket__delete(xsi->xsk);

    if (xsi->bp)
        gdxdp_xsk_bp_destroy(xsi->bp);

    free(xsi);
}

static int
__check_and_copy_config(struct gd_xdp_s *xdp, struct xsk_socket_info* xsi, 
    struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    memcpy(&xsi->gd_xsk_cfg, gd_xsk_cfg, sizeof(*gd_xsk_cfg));

   /// xsk config, 简单起见，这里要求对应ring size必须相等 
    if (xsi->gd_xsk_cfg.xsk_rx_ring_size != xdp->cfg.umem_cfg.fill_size)
        xsi->gd_xsk_cfg.xsk_rx_ring_size = xdp->cfg.umem_cfg.fill_size;

    if (xsi->gd_xsk_cfg.xsk_tx_ring_size != xdp->cfg.umem_cfg.comp_size)
        xsi->gd_xsk_cfg.xsk_tx_ring_size = xdp->cfg.umem_cfg.comp_size;
  
    return 0;
}

struct xsk_socket_info*
xdp_xsk_create(struct gd_xdp_s *xdp, struct gd_nic_info *nic, 
    int qid, bool rx, bool tx, struct gd_xdp_xsk_config *gd_xsk_cfg)
{
    struct xsk_socket_info *xsi = NULL;
    struct xsk_socket_config xsk_cfg;
    uint32_t prog_id = 0;
    int ret;
    struct xsk_ring_cons *rxr;
    struct xsk_ring_prod *txr;
    struct gd_xdp_config *cfg;

	if (!rx && !tx)
		goto out;
		
    xsi = calloc(1, sizeof(*xsi));
    if (!xsi)
        return NULL;

    if (0 != __check_and_copy_config(xdp, xsi, gd_xsk_cfg)) {
        nd_log_err(xdp->log, "__check_and_copy_config() failed");
        goto out;
    }

    cfg = &xdp->cfg;

    xsi->xdp = xdp;
    xsi->log = xdp->log;
    xsi->is_rx = rx;
    xsi->is_tx = tx;
    xsi->nic = nic;
    xsi->qid = qid;
    xsi->first_kick = 1;

    /// 创建xsk 内存池
    xsi->bp = gdxdp_xsk_bp_create(nic->nic_umem, xsi, &xsi->gd_xsk_cfg);
    if (!xsi->bp) {
        nd_log_err(xdp->log, "gdxdp_xsk_bp_create() failed");
        goto out;
    }


    xsk_cfg.rx_size = xdp->cfg.umem_cfg.rx_num_frames;//xsi->gd_xsk_cfg.xsk_rx_ring_size;
    xsk_cfg.tx_size = xdp->cfg.umem_cfg.tx_num_frames;//xsi->gd_xsk_cfg.xsk_tx_ring_size;
    xsk_cfg.libbpf_flags = XSK_LIBBPF_FLAGS__INHIBIT_PROG_LOAD;
    xsk_cfg.xdp_flags = cfg->xdp_flags;
    xsk_cfg.bind_flags = xsi->gd_xsk_cfg.xsk_bind_flags;

    rxr = rx ? &xsi->rx : NULL;
    txr = tx ? &xsi->tx : NULL;
    /// 
    /// xsk_socket__create_shared
    /*ret = xsk_socket__create(&xsi->xsk, 
                             nic->if_name,
                             qid, 
                             xsi->umem->umem, 
                             rxr,
                             txr,  
                             &xsk_cfg);*/

    ret = xsk_socket__create_shared(&xsi->xsk, 
                             nic->if_name,
                             qid, 
                             xsi->bp->uq->umem, 
                             rxr,
                             txr,  
                             &xsi->bp->uq->fq,
					         &xsi->bp->uq->cq,
                             &xsk_cfg);                         

    if (ret) {
        nd_log_err(xdp->log, "xsk_socket__create_shared() failed: %s", strerror(errno));
        goto out;
    }

    /// TODO: 需要这行代码?
    ret = bpf_get_link_xdp_id(nic->if_idx, &prog_id, cfg->xdp_flags);
    if (ret) {
        nd_log_err(xdp->log, "bpf_get_link_xdp_id() failed");
        goto out;
    }

    return xsi;

out:
    nd_log_err(xdp->log, 
        "create xdp socket failed, if_name=%s, qid=%d", 
        nic->if_name, qid);

    xdp_xsk_destroy(xsi);
    return NULL;
}

int 
xdp_xsk_get_fd(struct xsk_socket_info *xsk)
{
    return xsk_socket__fd(xsk->xsk);
}
