/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/08/12
 * Note:		
 *
 */

#include "gd_xdp_rx.h"
#include "gd_xdp_user.h"
#include "gd_xdp_api_def.h"
#include "../kern/gd_xdp_proto_parse.h"
#include "gd_xdp_xsk.h"
#include "gd_xdp_if.h"

static int
__process_packet(gd_xdp_t *xdp, struct xsk_socket_info *xsk, nd_uint64_t frame_addr,
        int len, struct gd_xdp_msg_vec *mv, int flag)
{
    struct ethhdr *eth;
	struct iphdr *iphdr;
	struct udphdr *udphdr;
    struct gd_xdp_msg *msg;
    int eth_type, ip_type;

    void *data = xsk_umem__get_data(xsk->bp->uq->buffer, frame_addr);
	void *data_end = (char *)data + len;	
	struct gd_hdr_cursor nh = { .pos = data };

    msg = &mv->msg[mv->comp_cnt];

    /// 实际上frame的有效性已在BPF中进行了合法性检查，安全起见，用户态再校验一次

    eth_type = gd_parse_ethhdr(&nh, data_end, &eth);

	if (eth_type != bpf_htons(ETH_P_IP))
        return -1;

    ip_type = gd_parse_iphdr(&nh, data_end, &iphdr);

    if (ip_type != IPPROTO_UDP)
        return -1;

    if (gd_parse_udphdr(&nh, data_end, &udphdr) < 0)
		return -1;

    msg->comp_len = bpf_ntohs(udphdr->len) - sizeof(*udphdr);

    if ((char *)nh.pos + msg->comp_len > (char *)data + len) {
        nd_log_err(xsk->log, "error: len=%d,p1=%p, p2=%p",
            len, (char *)nh.pos + msg->comp_len, (char *)data + len);
        return -1;
    }

    if (flag & exdp_txrx_flag_zero_copy)
        msg->data = nh.pos;
    else {
        /// 若copy模式，则用户需为@msg->data分配内存
        if (msg->comp_len > msg->size
            || !msg->data) {
            nd_log_err(xsk->log, "rx copy failed, comp_len=%d, size=%d, "
				"xsk=%p, if_name=%s, qid=%d",
                msg->comp_len, msg->size,
				xsk, xsk->nic->if_name, xsk->qid);
            return -1;
        }

        memcpy(msg->data, nh.pos, msg->comp_len);
    }

    memset(&msg->peer_addr, 0, sizeof(msg->peer_addr));
    msg->peer_addr.sin_family = AF_INET;
    msg->peer_addr.sin_port = udphdr->source;
    msg->peer_addr.sin_addr.s_addr = iphdr->saddr;

    memset(&msg->local_addr, 0, sizeof(msg->local_addr));
    msg->local_addr.sin_family = AF_INET;
    msg->local_addr.sin_port = udphdr->dest;
    msg->local_addr.sin_addr.s_addr = iphdr->daddr;

    msg->frame = frame_addr;

    mv->comp_cnt++;
    
    return 0;
}

int 
rx_recv_i(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *mv, int flag)
{
	unsigned int rcvd, i;
	uint32_t idx_rx = 0;
    gd_xdp_t *xdp = xsk->xdp;

    mv->comp_cnt = 0;

	rcvd = xsk_ring_cons__peek(&xsk->rx, mv->cnt, &idx_rx);
	if (0 == rcvd) {
        if (xsk_ring_prod__needs_wakeup(&xsk->bp->uq->fq)) {
            struct pollfd fds[1];
            fds[0].fd = xsk_socket__fd(xsk->xsk);
            fds[0].events = POLLIN;
            poll(fds, 1, 0);

            rcvd = xsk_ring_cons__peek(&xsk->rx, mv->cnt, &idx_rx);
        }
        
        if (0 == rcvd)
		    return -2;
    }

    if (rcvd > mv->cnt)
        rcvd = mv->cnt;

    for (i = 0; i < rcvd; i++) {
		uint64_t addr = xsk_ring_cons__rx_desc(&xsk->rx, idx_rx)->addr;
		uint32_t len = xsk_ring_cons__rx_desc(&xsk->rx, idx_rx++)->len;

        xsk->stats.rx_bytes += len;

		if (0 != __process_packet(xdp, xsk, addr, len, mv, flag)) {
            nd_log_warn(xsk->log, "__process_packet() failed, "
				"xsk=%p, if_name=%s, qid=%d, addr=%lu, len=%d",
				xsk, xsk->nic->if_name, xsk->qid, addr, len);
            gdxdp_xsk_bp_rx_put_frame(xsk->bp, addr);
            
        }
	}

    xsk_ring_cons__release(&xsk->rx, rcvd);
	xsk->stats.rx_packets += rcvd;

    return mv->comp_cnt;
}

int 
rx_recv(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *mv, int flag)
{
    int r;

    r = rx_recv_i(xsk, mv, flag);
    //uq_rx_prod_all(xsk->bp->uq);
    return r;
}

void
rx_recycle(struct xsk_socket_info *xsk, struct gd_xdp_msg_vec *mv)
{
    gdxdp_xsk_bp_rx_put_mv(xsk->bp, mv);
}


