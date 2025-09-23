/** Copyright (c) All rights reserved.
 * 
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2022/12/19
 * Note:		
 *
 */

#include "gd_xdp_umem.h"
#include "gd_xdp_user.h"
#include "gd_eth_packet.h"
#include "gd_xdp_api_def.h"
#include "gd_xdp_xsk.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>

#define TX_FFRAME_CACHE_SIZE    256

static inline int is_power_of_2(unsigned long n)
{
	return (n != 0 && ((n & (n - 1)) == 0));
}

static inline unsigned int get_power_of_2(unsigned int n)
{
	unsigned int i, t;
	if (!is_power_of_2(n)) {
		for (i = 1; i < 31; ++i) {
			t = ~((1 << i) - 1);
			if ((t & n) == 0) {
				return 1 << i;
			}
		}
	}
	return n;
}

static void
__uq_uinit(struct gdxdp_umem_queue *uq)
{
    nd_spinlock_destroy(&uq->cq_lock);
    nd_spinlock_destroy(&uq->fq_lock);

    if (uq->tx_umem_frame_addr)
        free(uq->tx_umem_frame_addr);
    if (uq->rx_umem_frame_addr)
        free(uq->rx_umem_frame_addr);


    if (uq->umem)
        xsk_umem__delete(uq->umem);

    if (uq->buffer)
        free(uq->buffer);
}

static nd_uint32_t umem_tx_num(struct gdxdp_nic_umem *nic_umem, int qid)
{
	int tx_proc_n;

	tx_proc_n = nic_umem->xdp->cfg.total_group_item_cnt / nic_umem->nic->max_que_cnt;
	if (qid < (nic_umem->xdp->cfg.total_group_item_cnt % nic_umem->nic->max_que_cnt))
		++tx_proc_n;

	return tx_proc_n;
}

static int umem_calc_for_cq(struct gdxdp_nic_umem *nic_umem, nd_uint32_t sndnum, int qid)
{
	nd_uint32_t tx_proc_n, sn;

	tx_proc_n = umem_tx_num(nic_umem, qid);

	if (!tx_proc_n)
		return 2;// cq can not be 0

	/* (xsk tx num + xsk user cache) * share process + dev tx num
	 * (ethtool -g dev to get the dev tx num)
	 *
	 * We must guarantee
	 *     1. All other tx proc cq caches are full
	 *     2. All tx proc tx is full
	 *     3. The channel ring of the network card corresponding to
	 *	  umem is full
	 *  We can still get the item from cq
	 *
	 *
	 * */
	sn = (sndnum + TX_FFRAME_CACHE_SIZE) * tx_proc_n;
	sn += nic_umem->nic->tx_ring_size;

	sn = get_power_of_2(sn);

	return sn;
}

static int 
__uq_init(struct gdxdp_nic_umem *nic_umem, struct gdxdp_umem_queue *uq, int qid)
{
    int i, ret, rx_num_frames, tx_num_frames;
    nd_uint64_t umem_buf_size, pos;
    struct xsk_umem_config umem_cfg;
    struct gd_xdp_s *xdp = nic_umem->xdp;
    struct gd_xdp_umem_config *cfg = &nic_umem->cfg;

    nd_spinlock_init(&uq->cq_lock);
    nd_spinlock_init(&uq->fq_lock);

    uq->nic_umem = nic_umem;
    uq->qid = qid;
    
    tx_num_frames = umem_calc_for_cq(nic_umem, cfg->tx_num_frames, qid);
    rx_num_frames = cfg->rx_num_frames * xdp->cfg.total_group_item_cnt;
    rx_num_frames = get_power_of_2(rx_num_frames);

    umem_buf_size = (tx_num_frames + rx_num_frames) * cfg->frame_len;

    uq->tx_num_frames = tx_num_frames;
    uq->rx_num_frames = rx_num_frames;

    /// 
    memset(&umem_cfg, 0, sizeof(umem_cfg));
    umem_cfg.fill_size = rx_num_frames;//cfg->fill_size;
    umem_cfg.comp_size = tx_num_frames;//cfg->comp_size
    umem_cfg.frame_size = cfg->frame_len;
    umem_cfg.frame_headroom = cfg->frame_headroom;
    umem_cfg.flags = cfg->flags;

    nd_log_trace(uq->nic_umem->log, "qid=%d, uq: tx_num_frames=%d, rx_num_frames=%d",
                uq->qid, tx_num_frames, rx_num_frames);

    if (posix_memalign(&uq->buffer,
                       getpagesize(),
                       umem_buf_size)) {
        goto out;
    }

    ret = xsk_umem__create(&uq->umem, 
                           uq->buffer, 
                           umem_buf_size, 
                           &uq->fq, 
                           &uq->cq,
                           &umem_cfg);
    if (ret) {
        nd_log_err(xdp->log, "xsk_umem__create error");
        goto out;
    }

    uq->tx_umem_frame_addr = malloc(tx_num_frames * sizeof(uint64_t));
    uq->rx_umem_frame_addr = malloc(rx_num_frames * sizeof(uint64_t));

    pos = 0;
    for (i = 0; i < tx_num_frames; i++) {
        uq->tx_umem_frame_addr[i] = pos;
        pos += cfg->frame_len;
    }
    uq->tx_umem_frame_free = tx_num_frames;

    for (i = 0; i < rx_num_frames; i++) {
        uq->rx_umem_frame_addr[i] = pos;
        pos += cfg->frame_len;
    }
    uq->rx_umem_frame_free = rx_num_frames;

    return 0;
out:
    __uq_uinit(uq);
    return -1;
}

static int
__uq_recyle_from_cq(struct gdxdp_umem_queue *uq)
{
	unsigned int completed, i, nb;
	uint32_t idx_cq = 0;

    nb = uq->tx_num_frames;

    completed = xsk_ring_cons__peek(&uq->cq,
					nb,
					&idx_cq);

    if (completed < 1) {
        return 0;
    }

    if (completed > nb)
        completed = nb;

    for (i = 0; i < completed; i++) {
		uq->tx_umem_frame_addr[uq->tx_umem_frame_free++] = *xsk_ring_cons__comp_addr(&uq->cq, idx_cq++);
    }

    xsk_ring_cons__release(&uq->cq, completed);

	return (int)completed;
}

static uint64_t
__uq_tx_get_frame(struct gdxdp_umem_queue *uq)
{
    uint64_t frame = INVALID_UMEM_FRAME;
    int b = 0;

    nd_spinlock_lock(&uq->cq_lock);

    if (uq->tx_umem_frame_free) {
        frame = uq->tx_umem_frame_addr[--uq->tx_umem_frame_free];
        goto out;
    }

    __uq_recyle_from_cq(uq);

    if (uq->tx_umem_frame_free) {
        frame = uq->tx_umem_frame_addr[--uq->tx_umem_frame_free];
        goto out;
    }

out:
    nd_spinlock_unlock(&uq->cq_lock);
    {
        //nd_log_trace(uq->nic_umem->log, "b=%d, qid=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d",
        //        b, uq->qid, uq->tx_umem_frame_free, uq->rx_umem_frame_free);
    }
    return frame;
}

static void
__uq_tx_put_frame(struct gdxdp_umem_queue *uq, uint64_t frame)
{
    if(frame == INVALID_UMEM_FRAME)
		return;

    nd_spinlock_lock(&uq->cq_lock);
	uq->tx_umem_frame_addr[uq->tx_umem_frame_free++] = frame;
    nd_spinlock_unlock(&uq->cq_lock);
}

static int
__uq_rx_prod_all(struct gdxdp_umem_queue *uq)
{
    nd_uint32_t i, stock_frames, ret, b = 1;
    __u32 idx_fq = 0;

    if (uq->rx_umem_frame_free == 0) 
        return 0;

    stock_frames = xsk_prod_nb_free(&uq->fq, uq->rx_umem_frame_free);
    if (stock_frames == 0)
        return 0;
    if (stock_frames > uq->rx_umem_frame_free)
        stock_frames = uq->rx_umem_frame_free;

    ret = xsk_ring_prod__reserve(&uq->fq, stock_frames, &idx_fq);
    /// 应该不会命中
    while (ret != stock_frames) {
        nd_assert(0);
        if (b) {
            b = 0;
            nd_log_warn(uq->nic_umem->log, "xsk_ring_prod__reserve mabay error: ret=%d, stock_frames=%d",
                ret, stock_frames);
        }
        ret = xsk_ring_prod__reserve(&uq->fq, stock_frames,
                            &idx_fq);
    }

    for (i = 0; i < stock_frames; i++) {
        *xsk_ring_prod__fill_addr(&uq->fq, idx_fq++) = uq->rx_umem_frame_addr[--uq->rx_umem_frame_free];
    }

    xsk_ring_prod__submit(&uq->fq, stock_frames);

    return (int)stock_frames;
}

int
uq_rx_prod_all(struct gdxdp_umem_queue *uq)
{
    nd_spinlock_lock(&uq->fq_lock);
    __uq_rx_prod_all(uq);
    nd_spinlock_unlock(&uq->fq_lock);
}

static int
__uq_rx_prod_i(struct gdxdp_umem_queue *uq, uint64_t *frame_lst, int lst_size)
{
    nd_uint32_t i, stock_frames, ret, b = 1;
    __u32 idx_fq = 0;

    stock_frames = xsk_prod_nb_free(&uq->fq, lst_size);
    if (stock_frames == 0)
        return 0;
    if (stock_frames > lst_size)
        stock_frames = lst_size;

    ret = xsk_ring_prod__reserve(&uq->fq, stock_frames, &idx_fq);
    /// 应该不会命中
    while (ret != stock_frames) {
        nd_assert(0);
        if (b) {
            b = 0;
            nd_log_warn(uq->nic_umem->log, "xsk_ring_prod__reserve mabay error: ret=%d, stock_frames=%d",
                ret, stock_frames);
        }
        ret = xsk_ring_prod__reserve(&uq->fq, stock_frames,
                            &idx_fq);
    }

    for (i = 0; i < stock_frames; i++) {
        *xsk_ring_prod__fill_addr(&uq->fq, idx_fq++) = frame_lst[i];
    }

    xsk_ring_prod__submit(&uq->fq, stock_frames);

    return (int)stock_frames;
}

static void
__uq_rx_put_framelist(struct gdxdp_umem_queue *uq, uint64_t *frame_lst, int lst_size)
{
    int r, i;

    nd_spinlock_lock(&uq->fq_lock);
    r = __uq_rx_prod_i(uq, frame_lst, lst_size);

    if (r < lst_size) {
        for (i = r; i < lst_size; i++) {
            uq->rx_umem_frame_addr[uq->rx_umem_frame_free++] = frame_lst[i];
        }
        goto out;
    }

    if (uq->rx_umem_frame_free) {
        __uq_rx_prod_all(uq);
    }

out:
    nd_spinlock_unlock(&uq->fq_lock);
}


void
gdxdp_umem_destroy(struct gdxdp_nic_umem *umem)
{
    if (!umem)
        return;

    if (umem->uq) {
        int i;
        for (i = 0; i < umem->nic->max_que_cnt; i++) {
            struct gdxdp_umem_queue *u = umem->uq[i];
            if (u) {
                __uq_uinit(u);
                free(u);
            }
        }

        free(umem->uq);
    }
    
    free(umem);
}

struct gdxdp_nic_umem*
gdxdp_umem_create(struct gd_xdp_s *xdp, struct gd_nic_info *nic, struct gd_xdp_umem_config *cfg)
{
    int i;
    struct gdxdp_nic_umem *umem;

    umem = calloc(1, sizeof(*umem));
    if (!umem)
        goto out;

    umem->xdp = xdp;
    umem->nic = nic;
    umem->log = xdp->log;
    
    memcpy(&umem->cfg, cfg, sizeof(struct gd_xdp_umem_config));
    
    umem->uq = malloc(nic->max_que_cnt * sizeof(struct gdxdp_umem_queue *));
    if (!umem->uq)
        goto out;

    memset(umem->uq, 0, nic->max_que_cnt * sizeof(struct gdxdp_umem_queue *));

    for (i = 0; i < nic->max_que_cnt; i++) {
        struct gdxdp_umem_queue *uq = calloc(1, sizeof(struct gdxdp_umem_queue));
        if (0 != __uq_init(umem, uq, i)) {
            nd_log_err(xdp->log, "__uq_init error");
            free(uq);
            goto out;
        }
        umem->uq[i] = uq;
    }
    
    return umem;

out:
    gdxdp_umem_destroy(umem);
    return NULL;
}


struct gdxdp_xsk_buffer_pool*
gdxdp_xsk_bp_create(struct gdxdp_nic_umem *umem, struct xsk_socket_info *xsk, 
    struct gd_xdp_xsk_config *xsk_cfg)
{
    int i;
    struct gdxdp_xsk_buffer_pool *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;

    p->umem = umem;
    p->xsk = xsk;
    p->uq = umem->uq[xsk->qid];
    p->tx_cache_size = TX_FFRAME_CACHE_SIZE;
    p->tx_umem_frame_addr = malloc(p->tx_cache_size * sizeof(uint64_t));

    if (xsk->is_tx) {
        nd_spinlock_lock(&p->uq->cq_lock);
        for (i = 0; i < p->tx_cache_size; i++) {
            if (p->uq->tx_umem_frame_free == 0)
                break;

            p->tx_umem_frame_addr[p->tx_umem_frame_free++] = 
                p->uq->tx_umem_frame_addr[--p->uq->tx_umem_frame_free];
        }
        nd_spinlock_unlock(&p->uq->cq_lock);
    }

    if (xsk->is_rx) {
        nd_spinlock_lock(&p->uq->fq_lock);
        __uq_rx_prod_all(p->uq);
        nd_spinlock_unlock(&p->uq->fq_lock);
    }

    nd_log_trace(p->uq->nic_umem->log, "bp: qid=%d, tx_umem_frame_free=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d",
                p->xsk->qid, p->tx_umem_frame_free, p->uq->tx_umem_frame_free, p->uq->rx_umem_frame_free);

    return p;
}

void 
gdxdp_xsk_bp_destroy(struct gdxdp_xsk_buffer_pool* p)
{
    if (!p) return;

    if (p->tx_umem_frame_addr)
        free(p->tx_umem_frame_addr);

    free(p);
}

/// tx 
static inline uint64_t 
__tx_bp_alloc(struct gdxdp_xsk_buffer_pool* p)
{
	uint64_t frame;
	if (p->tx_umem_frame_free == 0)
		return INVALID_UMEM_FRAME;

	frame = p->tx_umem_frame_addr[--p->tx_umem_frame_free];
	return frame;
}

static inline void 
__tx_bp_put(struct gdxdp_xsk_buffer_pool* p, uint64_t frame)
{
	p->tx_umem_frame_addr[p->tx_umem_frame_free++] = frame;
}

uint64_t
gdxdp_xsk_bp_tx_alloc_frame(struct gdxdp_xsk_buffer_pool* p)
{
    uint64_t addr;

    addr = __tx_bp_alloc(p);
    if (addr != INVALID_UMEM_FRAME)
        goto out;

    addr = __uq_tx_get_frame(p->uq);

out:
    if (0) {
    nd_log_trace(p->uq->nic_umem->log, "bp: tx_umem_frame_free=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d",
                p->tx_umem_frame_free, p->uq->tx_umem_frame_free, p->uq->rx_umem_frame_free);
    }
    return addr;
}

void
gdxdp_xsk_bp_tx_put_frame(struct gdxdp_xsk_buffer_pool* p, uint64_t addr)
{
    if (INVALID_UMEM_FRAME == addr)
        return;

    if (p->tx_umem_frame_free < p->tx_cache_size) {
        __tx_bp_put(p, addr);
        goto out;
    }

    __uq_tx_put_frame(p->uq, addr);

out:
    //nd_log_trace(p->uq->nic_umem->log, "bp: tx_umem_frame_free=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d",
    //            p->tx_umem_frame_free, p->uq->tx_umem_frame_free, p->uq->rx_umem_frame_free);

    return;
}

/// rx 

void
gdxdp_xsk_bp_rx_put_frame(struct gdxdp_xsk_buffer_pool* p, uint64_t addr)
{
    if (INVALID_UMEM_FRAME == addr)
        return;

    __uq_rx_put_framelist(p->uq, &addr, 1);
    if (0) {
    nd_log_trace(p->uq->nic_umem->log, "bp: tx_umem_frame_free=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d, addr=%lu",
                p->tx_umem_frame_free, p->uq->tx_umem_frame_free, p->uq->rx_umem_frame_free, addr);
    }
}

void
gdxdp_xsk_bp_rx_put_mv(struct gdxdp_xsk_buffer_pool* p, struct gd_xdp_msg_vec *mv)
{
    int i, n, cnt, mv_pos = 0;
    uint64_t addr[1024];

    cnt = mv->comp_cnt;

    while (cnt > 0) {
        n = nd_min(64, cnt);
        for (i = 0; i < n; i++) {
            addr[i] = (uint64_t)mv->msg[mv_pos++].frame;
        }
        __uq_rx_put_framelist(p->uq, addr, n);

        cnt -= n;
    }

    //nd_log_trace(p->uq->nic_umem->log, "bp: tx_umem_frame_free=%d, uq: tx_umem_frame_free=%d, rx_umem_frame_free=%d",
    //            p->tx_umem_frame_free, p->uq->tx_umem_frame_free, p->uq->rx_umem_frame_free);
}
