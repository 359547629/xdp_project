#ifndef __GDXQ_ENV_H__
#define __GDXQ_ENV_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "gd_quic_inc.h"
#include "gdxq_api_def.h"


struct gdxq_ins;
struct gdxq_ins_mgr;
struct gdxq_notify;

struct gdxq_client_choose_txport
{
    nd_spinlock_t lock;
    nd_uint_t ins_idx;
};

static ND_INLINE void
gdxq_cct_init(struct gdxq_client_choose_txport *cct){
    nd_spinlock_init(&cct->lock);
}

static ND_INLINE void
gdxq_cct_uninit(struct gdxq_client_choose_txport *cct){
    nd_spinlock_destroy(&cct->lock);
}

int
gdxq_cct_choose(struct gdxq_env *env, struct gdxq_ins **ins, struct sockaddr_in *local_addr);

struct gdxq_env
{
    GD_HXDP xdp;

    /// config
    struct gd_xdp_config xdp_cfg;
    struct gd_xdp_load_param load_param;
    struct gd_xdp_xsk_config xsk_cfg;

    /// 

    /// 
    nd_kvlist_t *kv;
    nd_log_info_t *log;
    nd_pool_t *pool;

    /// 
    struct gd_nic_info *nic;
    struct gdxq_ins_mgr *ins_mgr;

    struct gdxq_notify_pool *notify_pool;

    ///
    struct gdxq_client_choose_txport cct;

    int total_qcnt;
    int use_udp;

    nd_mutex_t cpu_affinity_mutex;
};

struct gdxq_env*
gdxq_env_create(struct gdxq_env_param *param);

void
gdxq_env_destroy(struct gdxq_env *env);

int
gdxq_addr_to_str(char* buf, struct sockaddr *addr, int socklen);

void 
env_set_cpu(struct gdxq_env *env);

xqc_usec_t xqc_timestamp();

#ifdef __cplusplus
}
#endif
#endif /// __GDXQ_ENV_H__