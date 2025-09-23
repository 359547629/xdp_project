/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_tx.h"
#include "gd_xdp_user.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_xsk.h"
#include "gd_xdp_if.h"
#include "gd_xdp_route.h"
#include "gd_eth_packet.h"

static inline int 
__kick(struct xsk_socket_info *xsk)
{
	int ret = 0;

	ret = sendto(xsk_socket__fd(xsk->xsk), NULL, 0, MSG_DONTWAIT, NULL, 0);

    if (ret < 0) {
		goto err;
	}

    xsk->tx_need_commit = 0;
    return 0;

err:
	return -2;
}

static int
__tx_enqueue(struct xsk_socket_info *xsk, uint64_t frame, int len)
{
    uint32_t tx_idx = 0;
    int ret;
    ret = xsk_ring_prod__reserve(&xsk->tx, 1, &tx_idx);
    if (ret != 1) {
        __kick(xsk);
        ret = xsk_ring_prod__reserve(&xsk->tx, 1, &tx_idx);
        if (ret != 1) {
			/*nd_log_warn(xsk->log, "tx_ring no space, "
				"xsk=%p, if_name=%s, qid=%d",
				xsk, xsk->nic->if_name, xsk->qid);*/
            return -2;
		}
    }

    xsk_ring_prod__tx_desc(&xsk->tx, tx_idx)->addr = (uint64_t)frame;
    xsk_ring_prod__tx_desc(&xsk->tx, tx_idx)->len = len;
    xsk_ring_prod__submit(&xsk->tx, 1);

    xsk->tx_need_commit++;
    xsk->outstanding_tx++;

    xsk->stats.tx_bytes += len;
    xsk->stats.tx_packets++;

    return 0;
}

static int
__tx_get_route_info(struct xsk_socket_info *xsk, struct gd_xdp_addr *addr, 
					struct sockaddr_in *to_add, struct sockaddr_in *lo_addr)
{
	addr->dmac = gd_route_lookup(xsk->xdp->route, to_add->sin_addr.s_addr);
	if (!addr->dmac) {
		nd_uint32_t ip = to_add->sin_addr.s_addr;
		nd_uint8_t* p = (nd_uint8_t*)(&ip);
		nd_log_warn(xsk->log, "The ip(%u.%u.%u.%u) has no matching mac_addr, "
				"xsk=%p, if_name=%s, qid=%d", 
				p[0], p[1], p[2], p[3],
				xsk, xsk->nic->if_name, xsk->qid);

		return -1;
	}
		
	addr->dst = to_add;
	addr->src = lo_addr ? lo_addr : &xsk->nic->if_addr;
	addr->smac = xsk->nic->mac_addr;
	
    return 0;
}

static int 
__tx_send_one(struct xsk_socket_info *xsk, struct sockaddr_in *to_addr, 
	struct sockaddr_in *lo_addr, char *buf, int size, int flags)
{
	struct gd_xdp_addr addr;
	uint64_t frame;
	char *frame_buf;
	const char *err_msg = "unkonow error";
	int ret;
	int len;

	/// 获取目的IP的MAC地址
    if (NULL == lo_addr ||
		0 != __tx_get_route_info(xsk, &addr, to_addr, lo_addr)) {
		err_msg = "__tx_get_route_info error";
    	ret = -3;
    	goto out;
    }

	/// 从内存池申请内存
	frame = gdxdp_xsk_bp_tx_alloc_frame(xsk->bp);
	if (frame == INVALID_UMEM_FRAME) {
		__kick(xsk);
		frame = gdxdp_xsk_bp_tx_alloc_frame(xsk->bp);
		if (frame == INVALID_UMEM_FRAME) {
			err_msg = "no tx buffers";
			ret = -4;
			goto out;
		}
    }

	/// 获取frame数据区指针
	frame_buf = xsk_umem__get_data(xsk->bp->uq->buffer, frame);

	/// 组udp包
	len = xdp_packet_udp_payload(addr.src, 
								 lo_addr->sin_port,
                                 addr.dst,
                                 addr.smac,
                                 addr.dmac,
                                 frame_buf, 
                                 buf, 
                                 size,
								 xsk->xdp->cfg.udp_tx_chksum);

	/// 将frame提交到tx_ring
	ret = __tx_enqueue(xsk, frame, len);
	if (ret) {
		err_msg = "tx_ring no space";
		gdxdp_xsk_bp_tx_put_frame(xsk->bp, frame);
		goto out;
	}

	return size;

out:
	nd_log_warn(xsk->log, 
		"send maybe error, msg=%s, ret=%d, xsk=%p, if_name=%s, qid=%d",
		err_msg,
		ret,
		xsk, xsk->nic->if_name, xsk->qid);
	return ret;
}

int
tx_send(struct xsk_socket_info *xsk, char *buf, int size, 
			struct sockaddr_in *to_addr, struct sockaddr_in *lo_addr, int flags)
{
	int r;
    r = __tx_send_one(xsk, to_addr, lo_addr, buf, size, flags);
	if (xsk->first_kick || (flags & exdp_tx_flags_kick)) {
		xsk->first_kick = 0;
		__kick(xsk);
	}

	return r;
}

int
tx_send_v(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *msg_vec, int flags)
{
	int i, r = 0;

	msg_vec->comp_cnt = 0;

	for (i = 0; i < msg_vec->cnt; i++, msg_vec->comp_cnt++) {
		struct gd_xdp_msg *m = &msg_vec->msg[i];
		r = __tx_send_one(xsk, &m->peer_addr, &m->local_addr, m->data, m->size, flags);
		if (r < 0) {
			if (r == -3) continue;
			else break; 
		}
	}

    if (xsk->first_kick || (flags & exdp_tx_flags_kick)) {
		xsk->first_kick = 0;
		__kick(xsk);
	}

	return msg_vec->comp_cnt ? msg_vec->comp_cnt : r;
}

void 
tx_kick(struct xsk_socket_info *xsk)
{
	__kick(xsk);
}

