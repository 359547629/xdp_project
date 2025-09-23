#ifndef __MY_GDXQ_FRAMEWORK_H__
#define __MY_GDXQ_FRAMEWORK_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "../gdxq/gdxq_api.h"
#include "my_prot.h"


struct my_gdxq_context_s;

typedef struct my_gdxq_thread_s{
    pthread_t th;
	int tid;
    int shutdown;
    /// 
    struct gdxq_ins *ins;
    struct my_gdxq_context_s *ctx;

    struct {
        nd_uint64_t in_pkts, in_bytes;
        nd_uint64_t out_pkts, out_bytes;
        nd_uint64_t min_rtt, max_rtt, sum_rtt, rtt_cnt;
    }stats;
}my_gdxq_thread_t;

static ND_INLINE void
my_gdxq_thread_reset_stats(my_gdxq_thread_t *t)
{
    t->stats.in_pkts = t->stats.out_pkts = 0;
    t->stats.in_bytes = t->stats.out_bytes = 0;
    t->stats.max_rtt = t->stats.sum_rtt = t->stats.rtt_cnt = 0;
    t->stats.min_rtt = -1;
}

typedef struct my_gdxq_context_s{
    struct gdxq_env *env;
    /// config
    struct gdxq_ins_group_param *ins_param;
    struct gdxq_env_param env_param;
    struct gdxq_callback quic_cb;


    /// thread
    my_gdxq_thread_t **ths;
    int ths_cnt;

    nd_kvlist_t *kv;
    /// 
    const char *cfg_fn;

    /// 
    void (*signal_cb)(int signal);
    void (*thread_fun_cb)(my_gdxq_thread_t *t);
}my_gdxq_context_t;

int
my_gdxq_main(my_gdxq_context_t *ctx, int argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif /// __MY_GDXQ_FRAMEWORK_H__
