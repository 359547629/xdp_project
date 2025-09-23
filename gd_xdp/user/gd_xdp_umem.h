#ifndef __GD_XDP_UMEM_H__
#define __GD_XDP_UMEM_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_xdp_include.h"
#include "gd_xdp_api_def.h"

#define INVALID_UMEM_FRAME UINT64_MAX
#define __umem_addr_to_ptr(x) (void*)(long)(x)

struct xsk_socket_info;
struct gd_xdp_s;
struct gdxdp_nic_umem;

struct gdxdp_umem_queue
{
    struct gdxdp_nic_umem *nic_umem;
    struct xsk_umem *umem;
    void *buffer;
    int qid;

    struct xsk_ring_prod fq;
    struct xsk_ring_cons cq;
    nd_spinlock_t fq_lock;
    nd_spinlock_t cq_lock;

    uint64_t *tx_umem_frame_addr;
    uint32_t tx_umem_frame_free;

    uint64_t *rx_umem_frame_addr;
    uint32_t rx_umem_frame_free;

    uint32_t tx_num_frames;
    uint32_t rx_num_frames;
};

struct gdxdp_xsk_buffer_pool
{
    struct gdxdp_umem_queue *uq;
    struct gdxdp_nic_umem *umem;
    struct xsk_socket_info *xsk;

    uint64_t *tx_umem_frame_addr;
    uint32_t tx_umem_frame_free;
    uint32_t tx_cache_size;
};

struct gdxdp_nic_umem
{
    struct gd_xdp_umem_config cfg;
    struct gd_nic_info *nic;
    nd_log_info_t *log;
    struct gd_xdp_s *xdp;
    struct gdxdp_umem_queue **uq;
};

int
uq_rx_prod_all(struct gdxdp_umem_queue *uq);

struct gdxdp_nic_umem*
gdxdp_umem_create(struct gd_xdp_s *xdp, struct gd_nic_info *nic, struct gd_xdp_umem_config *cfg);

void
gdxdp_umem_destroy(struct gdxdp_nic_umem *umem);


/// gdxdp_xsk_buffer_pool

struct gdxdp_xsk_buffer_pool*
gdxdp_xsk_bp_create(struct gdxdp_nic_umem *umem, struct xsk_socket_info *xsk, 
    struct gd_xdp_xsk_config *xsk_cfg);

void 
gdxdp_xsk_bp_destroy(struct gdxdp_xsk_buffer_pool* p);

/// tx 

uint64_t
gdxdp_xsk_bp_tx_alloc_frame(struct gdxdp_xsk_buffer_pool* p);

void
gdxdp_xsk_bp_tx_put_frame(struct gdxdp_xsk_buffer_pool* p, uint64_t addr);

/// rx 

void
gdxdp_xsk_bp_rx_put_frame(struct gdxdp_xsk_buffer_pool* p, uint64_t addr);

void
gdxdp_xsk_bp_rx_put_mv(struct gdxdp_xsk_buffer_pool* p, struct gd_xdp_msg_vec *mv);

#ifdef __cplusplus
}
#endif
#endif /// __GD_XDP_UMEM_H__