#ifndef __GDXQ_INS_H__
#define __GDXQ_INS_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"
#include "gdxq_api_def.h"
#include "gdxq_opt_queue.h"
#include "gdxq_notify.h"

struct gdxq_env;
struct gdxq_ins;
struct gd_quic_svr;
struct gd_quic_clt;

struct gdxq_ins_mgr;
struct gdxq_ins_group;

//#define TEST_INS_RTT
//#define TEST_INS_CAL

#define TEST_MAGIC  (0xabcd1234)
#define TEST_DATA_LEN   512

typedef struct {
        nd_uint64_t in_pkts, in_bytes;
        nd_uint64_t out_pkts, out_bytes;
        nd_uint64_t min_rtt, max_rtt, sum_rtt, rtt_cnt;
        nd_uint64_t last_tm;
        nd_uint64_t seed;

        nd_uint64_t rcv_cnt, tx_cnt;
        nd_uint64_t rcv_pkts, tx_pkts;
}ins_stats_t;

static ND_INLINE void
ins_stats_reset(ins_stats_t *t)
{
    t->in_pkts = 0;
    t->in_bytes = 0;
    t->out_pkts = 0;
    t->out_bytes = 0;

    t->min_rtt = -1;
    t->max_rtt = 0;
    t->sum_rtt = 0;
    t->rtt_cnt = 0;
    t->last_tm = 0;

    t->rcv_cnt = t->rcv_pkts = 0;
    t->tx_cnt = t->tx_pkts = 0;
}

struct gdxq_ins_event_context
{
    int fd;
    GD_HSOCK xsk;
    struct gdxq_ins *ins;
};

struct gdxq_ins
{
    struct gdxq_env *env;
    pthread_t th;
    int tid;

    ins_stats_t stats;

    /// 
    nd_timer_que_t *tq;
    nd_mini_fix_pool_t *tq_pool;
    nd_tq_node_t tq_node;
    struct sockaddr_in local_addr;

    ///
    struct gd_quic_svr *quic_svr_eng;
    struct gd_quic_clt *quic_clt_eng;

    struct gdxq_listener_callback listener_cb;

    /// 
    struct gdxq_opt_queue optq;

    /// 
    int efd;
    int wakeup_fd;
    struct gdxq_ins_event_context *wakeup_ctx;
    volatile int shutdown;
    int idx;
    int group_idx;

    /// 
    int udp_fd;
    struct gdxq_ins_event_context *udp_ctx;

    struct gdxq_ins_group *group;
    struct gd_xdp_xsk_group *xsk_group;
    struct gdxq_ins_event_context *tx_ctx;

    ///
    struct gdxq_lock_pool lock_pool;
};

struct gdxq_ins_group
{
    struct gdxq_ins_group_param ins_param;
    struct gd_xdp_xsk_group_ctx *group_ctx;
};

struct gdxq_ins_mgr
{
    struct gdxq_env *env;
    struct gdxq_ins **ins_lst;
    int ins_lst_cnt;

    struct gdxq_ins_group *group;
    int group_cnt;
};

struct gdxq_ins_mgr*
gdxq_ins_mgr_create(struct gdxq_env *env, struct gdxq_ins_group_param *ins_param, int param_cnt);

void
gdxq_ins_mgr_destroy(struct gdxq_ins_mgr *mgr);

int
gdxq_ins_mgr_start(struct gdxq_ins_mgr *mgr);

void
gdxq_ins_mgr_stop_and_wait(struct gdxq_ins_mgr *mgr);

//////////

int
gdxq_ins_tx(struct gdxq_ins *ins, void *buf, int buf_len,
    struct sockaddr_in *peer_addr, struct sockaddr_in *local_addr);

int
gdxq_ins_opt_enqueue(struct gdxq_ins *ins, struct gdxq_opt_data *opt);

nd_tq_node_t*
gdxq_ins_set_timer(struct gdxq_ins *ins, nd_uint64_t msec, 
    void(*handle_timer_out)(nd_tq_node_t *node, nd_uint64_t curr_us));

void
gdxq_ins_recycle_timer_node(struct gdxq_ins *ins, nd_tq_node_t* n);

gdxq_lock_t*
gdxq_ins_get_lock(struct gdxq_ins *ins);

void
gdxq_ins_put_lock(struct gdxq_ins *ins, gdxq_lock_t *k);
 

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_INS_H__
