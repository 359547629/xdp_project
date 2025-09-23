#ifndef __GD_XDP_XSK_H__
#define __GD_XDP_XSK_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_umem.h"

#define RX_BATCH_SIZE 64
#define INVALID_UMEM_FRAME UINT64_MAX


struct xsk_stats {
	uint64_t timestamp;
	uint64_t rx_packets;
	uint64_t rx_bytes;
	uint64_t tx_packets;
	uint64_t tx_bytes;
};

struct gd_nic_info;
struct gd_xdp_s;

struct xsk_socket_info
{
    struct xsk_ring_cons rx;
    struct xsk_ring_prod tx;
    struct gdxdp_xsk_buffer_pool *bp;
    struct xsk_socket *xsk;

	struct gd_xdp_xsk_config gd_xsk_cfg;

	uint32_t tx_need_commit;

    uint32_t outstanding_tx;

    struct xsk_stats stats;
    bool is_tx;
    bool is_rx;
	bool in_xsks_map;
	bool in_filter_map;
	int udp_bind_port;
	int xsksmap_key;

	struct gd_xdp_s *xdp;
    struct gd_nic_info *nic;
	int qid;

	nd_log_info_t *log;
	unsigned first_kick:1;
};

struct xsk_socket_info*
xdp_xsk_create(struct gd_xdp_s *xdp, struct gd_nic_info *nic, int qid, bool rx, bool tx, 
	struct gd_xdp_xsk_config *gd_xsk_cfg);

void 
xdp_xsk_destroy(struct xsk_socket_info *xsi);

int 
xdp_xsk_get_fd(struct xsk_socket_info *xsk);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_XSK_H__
